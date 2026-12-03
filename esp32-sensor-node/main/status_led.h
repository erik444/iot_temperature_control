#pragma once

/* One-time hardware setup. Call once from app_run() before the output task starts. */
void status_led_init(void);

/* Does one unit of work (toggle LED state) and returns. Called periodically
   by the output task's own loop — this function does not delay/block. */
void status_led_handler(void);
