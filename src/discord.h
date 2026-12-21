/* discord.h - "Listening to" status in Discord. Does nothing while Discord isn't running. */
#ifndef DISCORD_H
#define DISCORD_H
/* call each frame; song "" clears the status. by: the line under the song ("by Stalker").
   playing: 0 paused, 1 playing, 2 editing (Playing Kollapse, pos_ms = time spent editing) */
void discord_set(int on, const char *song, const char *by, int playing, int pos_ms, int len_ms);
#endif
