#ifndef UL_THREAD_SYNC_H
#define UL_THREAD_SYNC_H

#ifdef __cplusplus
extern "C" {
#endif

void ul_thread_sync_init(void);
void ul_thread_sync_lock(void);
void ul_thread_sync_unlock(void);

#ifdef __cplusplus
}
#endif

#endif