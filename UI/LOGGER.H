#pragma once
#include "TYPES.H"

void log_ok(const char *msg);
void log_err(const char *msg);
void log_warn(const char *msg);
void log_info(const char *msg);
void log_raw(const char *msg);

void log_progress_start(const char *msg);
void log_progress_tick(void);
void log_progress_ok(const char *msg);
void log_progress_fail(const char *msg, const char *err);
