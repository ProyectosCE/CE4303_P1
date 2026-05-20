#ifndef IO_TASK_H
#define IO_TASK_H

int io_task_start(int interval_ms);
void io_task_stop(void);
int io_task_is_running(void);

#endif