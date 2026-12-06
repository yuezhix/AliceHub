/* Which PassRegister files hold gallery unlocks (CG mode, replay mode, music mode).
 * Shared by the engine's PassRegister HLL and the Hub's full-CG page. */
#ifndef XSYSTEM4_GALLERY_REGISTER_H
#define XSYSTEM4_GALLERY_REGISTER_H

#include <stdbool.h>
#include <string.h>
#include <strings.h>

static inline bool gallery_bytes_has(const char *s, const char *needle)
{
	return strstr(s, needle) != NULL;
}

static inline bool gallery_ascii_has(const char *s, const char *needle)
{
	size_t n = strlen(needle);
	for (; *s; s++)
		if (!strncasecmp(s, needle, n))
			return true;
	return false;
}

/* Names seen so far: AFCGMode.asd / AFMemMode.asd / AFBGMMode.asd (AFL titles)
 * and ＣＧモード.asd / 回想モード.asd / 音楽モード.asd (adv_sys titles), in
 * Shift-JIS, GBK or UTF-8 depending on the release. */
static inline bool gallery_register_name(const char *name)
{
	if (!name)
		return false;
	size_t len = strlen(name);
	if (len < 5 || strcasecmp(name + len - 4, ".asd"))
		return false;
	static const char *const ascii[] = { "CGMode", "MemMode", "BGMMode" };
	for (size_t i = 0; i < sizeof(ascii) / sizeof(*ascii); i++)
		if (gallery_ascii_has(name, ascii[i]))
			return true;
	static const char *const bytes[] = {
		"\x82\x62\x82\x66", "\xa3\xc3\xa3\xc7", "\xef\xbc\xa3\xef\xbc\xa7", /* ＣＧ */
		"\x89\xf1\x91\x7a", "\xbb\xd8\xcf\xeb", "\xe5\x9b\x9e\xe6\x83\xb3", /* 回想 */
		"\x89\xb9\x8a\x79", "\xe9\x9f\xb3\xe6\xa5\xbd",                     /* 音楽 */
		"\xd2\xf4\xc0\xd6", "\xe9\x9f\xb3\xe4\xb9\x90",                     /* 音乐 */
	};
	for (size_t i = 0; i < sizeof(bytes) / sizeof(*bytes); i++)
		if (gallery_bytes_has(name, bytes[i]))
			return true;
	return false;
}

#endif /* XSYSTEM4_GALLERY_REGISTER_H */
