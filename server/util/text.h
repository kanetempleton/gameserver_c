#ifndef H_TEXTUTIL
#define H_TEXTUTIL
#include <stddef.h>

/* Splits s in place on every occurrence of the exact string delim (unlike
 * strtok, which splits on any of its characters). Empty pieces are kept.
 * Returns the number of pieces stored in out (at most max). */
int splitExact(char* s, const char* delim, char** out, int max);

/* Display names for tiles and NPCs: 1..maxLen characters of letters,
 * digits, spaces and - ' . ! ?  (no leading/trailing space). */
int validDisplayName(const char* s, int maxLen);

/* Free text (dialogue lines): printable ASCII, no protocol characters
 * ( ; + | ^ ~ \ ). Length 1..maxLen. */
int validFreeText(const char* s, int maxLen);

/* Pixel art: exactly ART_LEN characters from ART_ALPHABET. */
#define ART_SIZE 32
#define ART_LEN (ART_SIZE * ART_SIZE)
#define ART_ALPHABET "0123456789abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ-_"
int validArt(const char* s);
int artIsBlank(const char* s);       /* every pixel transparent */

/* Writes data to path via a temporary file + rename, so a crash never
 * leaves a half-written file behind. Returns 0 on success. */
int writeFileAtomic(const char* path, const char* data);

/* Reads up to cap-1 bytes of a file into buf (NUL-terminated).
 * Returns the number of bytes read, or -1 if the file can't be opened. */
int readFileInto(const char* path, char* buf, size_t cap);

/* Creates a directory (and its parents). */
void makeDirs(const char* path);

/* Copies every file in seedDir into dataDir that doesn't exist there yet
 * (recursively). Used to seed the live world from the repository. */
void seedMissingFiles(const char* seedDir, const char* dataDir);

/* Truncates long strings for log output. */
const char* logSnippet(const char* s);
#endif
