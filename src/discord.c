/* discord.c - "Listening to" status over Discord's local IPC (a named pipe or unix socket).
   A thread sends what discord_set last asked for; nothing leaves the PC except to the Discord app. */
#include <stdio.h>
#include <string.h>
#include <time.h>
#ifdef _WIN32
#include <windows.h>
#else
#include <stdlib.h>
#include <unistd.h>
#include <sys/socket.h>
#include <sys/un.h>
#include "compat.h"
#define GetCurrentProcessId getpid
#endif
#include "discord.h"

#define APP_ID "1584566229908066437"   /* the Discord application named Kollapse */

static CRITICAL_SECTION lock;
static int started, want_on, want_play, want_len, gen, sent_gen = -1;
static long long want_start;                               /* epoch seconds the song began, as if never paused */
static char want_song[160], want_by[160];

#ifdef _WIN32
static HANDLE pipe = INVALID_HANDLE_VALUE;
static int io_open(void)
{
    char name[32];
    for (int i = 0; i < 10; i++) {
        snprintf(name, sizeof name, "\\\\.\\pipe\\discord-ipc-%d", i);
        pipe = CreateFileA(name, GENERIC_READ | GENERIC_WRITE, 0, NULL, OPEN_EXISTING, 0, NULL);
        if (pipe != INVALID_HANDLE_VALUE) return 1;
    }
    return 0;
}
static int io_write(const void *b, int n) { DWORD w; return WriteFile(pipe, b, n, &w, NULL) && (int)w == n; }
static int io_read(void *b, int n)
{
    for (int got = 0; got < n; ) { DWORD r; if (!ReadFile(pipe, (char *)b + got, n - got, &r, NULL) || !r) return 0; got += r; }
    return 1;
}
static void io_close(void) { if (pipe != INVALID_HANDLE_VALUE) CloseHandle(pipe); pipe = INVALID_HANDLE_VALUE; }
#else
static int sock = -1;
static int io_open(void)
{
    const char *env[] = { "XDG_RUNTIME_DIR", "TMPDIR", "TMP", "TEMP" }, *sub[] = { "", "app/com.discordapp.Discord/", "snap.discord/" };
    char dir[200];
    for (int e = 0; e < 5; e++) {
        const char *d = e < 4 ? getenv(env[e]) : "/tmp";
        if (!d || !*d) continue;
        for (int s = 0; s < 3; s++)
            for (int i = 0; i < 10; i++) {
                struct sockaddr_un a = { .sun_family = AF_UNIX };
                snprintf(dir, sizeof dir, "%s/%sdiscord-ipc-%d", d, sub[s], i);
                if (strlen(dir) >= sizeof a.sun_path) continue;
                strcpy(a.sun_path, dir);
                if ((sock = socket(AF_UNIX, SOCK_STREAM, 0)) < 0) return 0;
                if (!connect(sock, (struct sockaddr *)&a, sizeof a)) return 1;
                close(sock); sock = -1;
            }
    }
    return 0;
}
static int io_write(const void *b, int n) { return send(sock, b, n, MSG_NOSIGNAL) == n; }
static int io_read(void *b, int n)
{
    for (int got = 0; got < n; ) { ssize_t r = recv(sock, (char *)b + got, n - got, 0); if (r <= 0) return 0; got += (int)r; }
    return 1;
}
static void io_close(void) { if (sock >= 0) close(sock); sock = -1; }
#endif

/* one frame out, one frame back (the reply is read and dropped so the pipe never fills) */
static int frame(int op, const char *json)
{
    unsigned char h[8]; int n = (int)strlen(json);
    memcpy(h, &op, 4); memcpy(h + 4, &n, 4);               /* little-endian on every target */
    if (!io_write(h, 8) || !io_write(json, n) || !io_read(h, 8)) return 0;
    int len; memcpy(&len, h + 4, 4);
    char junk[512];
    while (len > 0) { int k = len < (int)sizeof junk ? len : (int)sizeof junk; if (!io_read(junk, k)) return 0; len -= k; }
    return 1;
}

/* JSON string body: escapes, and bytes past ASCII read as Latin-1 (module text has no set encoding) */
static void jstr(char *o, size_t n, const char *s)
{
    size_t k = 0;
    for (; *s && k + 7 < n; s++) {
        unsigned char c = (unsigned char)*s;
        if (c == '"' || c == '\\') { o[k++] = '\\'; o[k++] = c; }
        else if (c < 32) o[k++] = ' ';
        else if (c < 128) o[k++] = c;
        else { o[k++] = (char)(0xC0 | c >> 6); o[k++] = (char)(0x80 | (c & 63)); }
    }
    while (k && o[k - 1] == ' ') k--;                      /* Discord wants 2..128 characters */
    if (k < 2) { o[k++] = ' '; o[k++] = ' '; }
    o[k] = 0;
}

static DWORD WINAPI worker(LPVOID arg)
{
    (void)arg;
    int up = 0, nonce = 0;
    for (;; Sleep(up ? 4000 : 15000)) {                    /* Discord takes 5 updates in 20 s; retry the pipe slowly */
        EnterCriticalSection(&lock);
        int g = gen, on = want_on, play = want_play, len = want_len; long long st = want_start;
        char song[400], state[400], raw[200];
        int clear = !want_song[0];
        snprintf(raw, sizeof raw, "%s%s%s", play ? "" : "Paused", !play && want_by[0] ? " - " : "", want_by);   /* play: 0 paused 1 playing 2 editing */
        jstr(song, sizeof song, want_song); jstr(state, sizeof state, raw);
        LeaveCriticalSection(&lock);
        if (!on) { if (up) { io_close(); up = 0; sent_gen = -1; } continue; }
        if (!up) {
            if (!io_open()) continue;
            if (!frame(0, "{\"v\":1,\"client_id\":\"" APP_ID "\"}")) { io_close(); continue; }
            up = 1; sent_gen = -1;
        }
        if (g == sent_gen) continue;
        char j[1600], ts[64] = "";
        if (play == 2) snprintf(ts, sizeof ts, ",\"timestamps\":{\"start\":%ld}", (long)st);   /* time spent editing */
        else if (play && len > 0) snprintf(ts, sizeof ts, ",\"timestamps\":{\"start\":%ld,\"end\":%ld}", (long)st, (long)(st + len));
        if (clear) snprintf(j, sizeof j, "{\"cmd\":\"SET_ACTIVITY\",\"args\":{\"pid\":%d},\"nonce\":\"%d\"}", (int)GetCurrentProcessId(), ++nonce);
        else snprintf(j, sizeof j,
            "{\"cmd\":\"SET_ACTIVITY\",\"nonce\":\"%d\",\"args\":{\"pid\":%d,\"activity\":{\"type\":%d,\"details\":\"%s\",\"state\":\"%s\"%s,"
            "\"assets\":{\"large_image\":\"kollapse\",\"large_text\":\"Kollapse " KOLLAPSE_VERSION "\"},"   /* Rich Presence art asset */
            "\"buttons\":[{\"label\":\"Get Kollapse\",\"url\":\"https://github.com/BaxterWolf/Kollapse\"}]}}}",
            ++nonce, (int)GetCurrentProcessId(), play == 2 ? 0 : 2, song, state, ts);   /* Playing / Listening to */
        if (frame(1, j)) sent_gen = g; else { io_close(); up = 0; }
    }
    return 0;
}

void discord_set(int on, const char *song, const char *by, int playing, int pos_ms, int len_ms)
{
    if (!started) { InitializeCriticalSection(&lock); started = 1; CreateThread(NULL, 0, worker, NULL, 0, NULL); }
    long long st = (long long)time(NULL) - pos_ms / 1000;
    EnterCriticalSection(&lock);
    song = song ? song : ""; by = by ? by : "";
    if (on != want_on || playing != want_play || strcmp(song, want_song) || strcmp(by, want_by) || len_ms / 1000 != want_len
        || (playing && (st - want_start > 2 || want_start - st > 2))) {   /* a seek or restart moves the bar */
        want_on = on; want_play = playing; want_len = len_ms / 1000; want_start = st;
        snprintf(want_song, sizeof want_song, "%s", song); snprintf(want_by, sizeof want_by, "%s", by);
        gen++;
    }
    LeaveCriticalSection(&lock);
}
