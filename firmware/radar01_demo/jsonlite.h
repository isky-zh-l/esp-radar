#ifndef RADAR01_JSONLITE_H
#define RADAR01_JSONLITE_H
/* ============================================================
   jsonlite.h —— 极简 JSON 取值器（不建 DOM，纯指针扫描）
   ------------------------------------------------------------
   只做这个项目需要的事：从一个对象字符串里取数字/字符串。
   不依赖 Arduino，PC 上也能编、也能测。
   ============================================================ */

#include <string.h>
#include <stdlib.h>

static inline const char *jSkipWs(const char *p) {
  while (*p == ' ' || *p == '\t' || *p == '\r' || *p == '\n') p++;
  return p;
}

static inline const char *jStringEnd(const char *p, const char *e) {
  for (++p; p < e; p++) {
    if (*p == '"') return p;
    if (*p == '\\' && p + 1 < e) ++p;
  }
  return e;
}

static inline const char *jMatchBrace(const char *p, const char *e) {
  int depth = 0;
  for (; p < e; p++) {
    if (*p == '"') {
      p = jStringEnd(p, e);
      if (p == e) break;
    } else if (*p == '{' || *p == '[') {
      ++depth;
    } else if ((*p == '}' || *p == ']') && --depth == 0) {
      return p;
    }
  }
  return e;
}

/* 在当前对象层找键，跳过嵌套的对象和数组。 */
static inline const char *jKey(const char *b, const char *e, const char *key) {
  const char *p = jSkipWs(b);
  if (p >= e || *p != '{') return nullptr;
  size_t len = strlen(key);
  p = jSkipWs(p + 1);
  while (p < e && *p == '"') {
    const char *end = jStringEnd(p, e);
    if (end >= e) break;
    bool match = (size_t)(end - p - 1) == len && memcmp(p + 1, key, len) == 0;
    p = jSkipWs(end + 1);
    if (p >= e || *p != ':') break;
    p = jSkipWs(p + 1);
    if (p >= e) break;
    if (match) return p;

    if (*p == '"') p = jStringEnd(p, e);
    else if (*p == '{' || *p == '[') p = jMatchBrace(p, e);
    else {
      while (p < e && *p != ',' && *p != '}') ++p;
      if (p < e && *p == ',') { p = jSkipWs(p + 1); continue; }
      break;
    }
    if (p >= e) break;
    p = jSkipWs(p + 1);
    if (p >= e || *p != ',') break;
    p = jSkipWs(p + 1);
  }
  return nullptr;
}

static inline bool jNum(const char *b, const char *e, const char *key, float &out) {
  const char *v = jKey(b, e, key);
  if (!v || v >= e) return false;
  char tmp[24];
  int n = 0;
  while (v < e && n < 23 && ((*v >= '0' && *v <= '9') || *v == '-' || *v == '+' ||
                             *v == '.' || *v == 'e' || *v == 'E')) {
    tmp[n++] = *v++;
  }
  tmp[n] = 0;
  if (n == 0) return false;
  char *end;
  float value = strtof(tmp, &end);
  if (end != tmp + n) return false;
  out = value;
  return true;
}

static inline bool jStr(const char *b, const char *e, const char *key, char *out, int cap) {
  const char *v = jKey(b, e, key);
  if (!v || v >= e || *v != '"') return false;
  const char *end = jStringEnd(v, e);
  if (end >= e || cap <= 0) return false;
  v++;
  int n = 0;
  while (v < end && n < cap - 1) {
    char c = *v++;
    if (c == '\\' && v < end) {
      c = *v++;
      if (c == 'u' && end - v >= 4) {
        v += 4;
        c = '?'; /* 当前界面使用拉丁字库 */
      } else if (c != '"' && c != '\\' && c != '/') c = ' ';
    }
    out[n++] = c;
  }
  out[n] = 0;
  /* 去掉尾随空格："MU1582 " → "MU1582" */
  while (n > 0 && (out[n - 1] == ' ' || out[n - 1] == '\t')) out[--n] = 0;
  return true;
}

#endif /* RADAR01_JSONLITE_H */
