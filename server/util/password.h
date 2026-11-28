#ifndef H_PASSWORD
#define H_PASSWORD

/*
 * Password hashing for the login files in data/login/.
 *
 * Passwords are stored as PBKDF2-HMAC-SHA256 with a random 16-byte salt:
 *
 *     $pbkdf2-sha256$<iterations>$<salt hex>$<hash hex>
 *
 * Self-contained (no OpenSSL / libcrypt), so it builds the same on macOS and
 * Linux.
 */

#define PASSWORD_HASH_MAX 160

/* Writes a new hash string for `password` into `out` (at least
 * PASSWORD_HASH_MAX bytes). Returns 0 on success, -1 on failure. */
int password_hash(const char* password, char* out);

/* Returns 1 if `password` matches `stored` (a hash made by password_hash),
 * 0 otherwise. */
int password_verify(const char* password, const char* stored);

/* Returns 1 if `stored` looks like a hash made by password_hash (as opposed to
 * a legacy plaintext password). */
int password_is_hash(const char* stored);

#endif
