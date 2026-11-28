#ifndef H_MESSAGES
#define H_MESSAGES
/* Private messages between players, kept even when the other player is
 * offline.
 *
 *  data/messages/<a>__<b>.txt     one conversation (names sorted): <time> <from> <text>
 *  data/messages/inbox/<name>.txt one line per conversation: <other> <unread> <last time>
 */
#define PM_MAX_LEN 120
#define PM_KEEP 200            /* messages kept per conversation */

int pm_store(const char* from, const char* to, const char* text, long when);
/* Fills out with "other,unread|other,unread|..." newest first. */
void pm_list(const char* name, char* out, int cap);
/* Fills out with the last messages "time~from~text|..." and marks them read. */
void pm_history(const char* name, const char* other, char* out, int cap);
#endif
