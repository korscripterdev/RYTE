/* The offline completion engine as a C interface, for front ends that are not Qt GUI programs
 * (the terminal IDE written in Rust links ryte_completion and calls these through FFI).
 *
 * All strings are UTF-8. Requests and results are JSON so the interface stays stable while the
 * engine grows: unknown fields are ignored, missing fields take their defaults.
 *
 * Request:  {"language":"cpp","file":"/p/a.cpp","text":"…","position":120,"version":3,
 *            "mode":"list"|"inline","explicit":false,"maxLines":8,"budgetMs":1000,"indent":"    "}
 * Result:   {"version":3,"elapsedMs":12,"profile":"Balanced","timedOut":false,
 *            "candidates":[{"label":"…","insert":"…","replaceBefore":2,"caretOffset":-1,
 *                           "detail":"…","documentation":"…","kind":"method","origin":"member",
 *                           "rule":"","confidence":0.7}]}
 * Feedback: {"language":"cpp","accepted":true,"candidate":{…one candidate of a result…}}
 *
 * The engine is synchronous here; call it from a worker thread to keep a UI responsive. One
 * handle may be used from several threads at once.
 */
#ifndef RYTE_COMPLETION_C_H
#define RYTE_COMPLETION_C_H

#ifdef __cplusplus
extern "C" {
#endif

typedef struct ryte_completion ryte_completion;

/* options: {"performance":"auto"|"eco"|"balanced"|"full","learning":true,"projectIndex":true,
 *           "excludes":["*.min.js"],"minimumConfidence":0.5,"dataDir":"…","cacheDir":"…"} or NULL */
ryte_completion *ryte_completion_create(const char *options_json);
void ryte_completion_destroy(ryte_completion *engine);
/* Indexes the project synchronously (up to budget_ms; <= 0 means no limit). Returns files parsed. */
int ryte_completion_set_project(ryte_completion *engine, const char *root, int budget_ms);
/* Returns a JSON result; free it with ryte_completion_free. */
char *ryte_completion_complete(ryte_completion *engine, const char *request_json);
/* Hover information for the word at the request's position, as JSON {"name","kind","type",
 * "signature","documentation"} or "null". Free it with ryte_completion_free. */
char *ryte_completion_describe(ryte_completion *engine, const char *request_json);
void ryte_completion_feedback(ryte_completion *engine, const char *feedback_json);
void ryte_completion_file_saved(ryte_completion *engine, const char *path, const char *text);
void ryte_completion_free(char *text);
/* The interface version (incremented when a field changes meaning). */
int ryte_completion_api_version(void);

#ifdef __cplusplus
}
#endif

#endif
