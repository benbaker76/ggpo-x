/* -----------------------------------------------------------------------
 * GGPO.net (http://ggpo.net)  -  Copyright 2009 GroundStorm Studios, LLC.
 *
 * Use of this software is governed by the MIT license that can be found
 * in the LICENSE file.
 */

#ifndef _LOG_H
#define _LOG_H

#if GGPO_NO_LOG
static inline void Log(const char *, ...) { }
static inline void Logv(const char *, va_list) { }
#else
extern void Log(const char *fmt, ...);
extern void Logv(const char *fmt, va_list list);
extern void Logv(FILE *fp, const char *fmt, va_list args);
#endif
extern void LogFlush();
extern void LogFlushOnLog(bool flush);

#endif
