/*
 * C
 *
 * Copyright 2026 MicroEJ Corp. All rights reserved.
 * Use of this source code is governed by a BSD-style license that can be found with this software.
 * Build: 7E4D1F7C.
 */

#ifndef LLFS_RESOURCE_JOBS_H
#define LLFS_RESOURCE_JOBS_H

/**
 * @file
 * @brief LLFS native resources: the registration of open files and directories, and the jobs that use them.
 *
 * Only the LLFS natives include this header. The file system helpers must not use it.
 *
 * @author MicroEJ Developer Team
 * @version 3.0.0
 */

#include <stdbool.h>
#include <stdint.h>
#include "sni.h"
#include "microej_async_worker.h"

#ifdef __cplusplus
extern "C" {
#endif

/**
 * @brief Resource type of a file.
 */
#define LLFS_RESOURCE_FILE (0)

/**
 * @brief Resource type of a directory.
 */
#define LLFS_RESOURCE_DIRECTORY (1)

/**
 * @brief Initializes the table that tracks the jobs of the open files and directories, and the mutex that serializes
 * the actions of the file system helper.
 *
 * When it fails, a RuntimeException is pending when it returns, and every tracked job is refused.
 */
void LLFS_resource_jobs_initialize(void);

/**
 * @brief Queues a job for a file or a directory in the FS worker, and tracks it until its action returns.
 *
 * It must be called within the virtual machine task. The action must be a <code>_tracked</code> action defined with
 * <code>LLFS_TRACKED_ACTION</code>, which ends the tracking. When the job cannot be tracked, it is not queued: the
 * application could stop while the job runs, and its file would then be closed under the job.
 *
 * @param[in] resource_type <code>LLFS_RESOURCE_FILE</code> or <code>LLFS_RESOURCE_DIRECTORY</code>.
 * @param[in] resource_id the file identifier or the directory ID.
 * @param[in] job the job to execute.
 * @param[in] action the <code>_tracked</code> action to execute asynchronously.
 * @param[in] on_done the <code>SNI_callback</code> called when the job is done.
 *
 * @return <code>MICROEJ_ASYNC_WORKER_OK</code> when the job is queued, else <code>MICROEJ_ASYNC_WORKER_ERROR</code>.
 * On error, an exception is pending and the caller must free the job.
 */
MICROEJ_ASYNC_WORKER_status_t LLFS_async_exec_tracked(int32_t resource_type, int32_t resource_id,
                                                      MICROEJ_ASYNC_WORKER_job_t *job,
                                                      MICROEJ_ASYNC_WORKER_action_t action, SNI_callback on_done);

/**
 * @brief Ends the tracking of a job, and closes its file or directory when it is the last job of a stopped application.
 *
 * Only the <code>_tracked</code> actions call it.
 *
 * @param[in] resource_type <code>LLFS_RESOURCE_FILE</code> or <code>LLFS_RESOURCE_DIRECTORY</code>.
 * @param[in] resource_id the file identifier or the directory ID.
 */
void LLFS_job_done(int32_t resource_type, int32_t resource_id);

/**
 * @brief Registers an opened file or directory as an SNI native resource, so that the Core Engine closes it when the
 * application that opened it stops.
 *
 * It must be called within the virtual machine task. When the registration fails, it closes the file or the directory,
 * and a RuntimeException is pending when it returns.
 *
 * @param[in] resource_type <code>LLFS_RESOURCE_FILE</code> or <code>LLFS_RESOURCE_DIRECTORY</code>.
 * @param[in] resource_id the file identifier or the directory ID.
 *
 * @return <code>resource_id</code> on success, else <code>LLFS_NOK</code>.
 */
int32_t LLFS_register_resource(int32_t resource_type, int32_t resource_id);

/**
 * @brief Unregisters a file or a directory that the application closes.
 *
 * Call it once the close job is queued: the worker closes the resource even if the thread is killed before the job is
 * done, so the Core Engine must not close it a second time when the application stops.
 *
 * @param[in] resource_type <code>LLFS_RESOURCE_FILE</code> or <code>LLFS_RESOURCE_DIRECTORY</code>.
 * @param[in] resource_id the file identifier or the directory ID.
 */
void LLFS_unregister_resource(int32_t resource_type, int32_t resource_id);

/**
 * @brief Takes the mutex that serializes the actions of the file system helper.
 *
 * The close of a stopped application runs a close action in the virtual machine task, while the FS worker can run
 * another action: the helpers are not required to be safe against two tasks.
 *
 * @return true when the mutex is taken. When it returns false, the caller must not call
 * <code>LLFS_helper_unlock()</code>, but it still runs the action: an action that never runs leaves its Java thread
 * waiting.
 */
bool LLFS_helper_lock(void);

/**
 * @brief Gives back the mutex taken by <code>LLFS_helper_lock()</code>.
 */
void LLFS_helper_unlock(void);

/**
 * @brief Defines the function <code>_action ## _locked</code>, which runs <code>_action</code> under the mutex of
 * <code>LLFS_helper_lock()</code>.
 *
 * @param _action the action of the file system helper.
 */
#define LLFS_LOCKED_ACTION(_action)                                        \
		static void _action ## _locked(MICROEJ_ASYNC_WORKER_job_t * job) { \
			bool locked = LLFS_helper_lock();                              \
			_action(job);                                                  \
			if (locked) {                                                  \
				LLFS_helper_unlock();                                      \
			}                                                              \
		}

/**
 * @brief Defines the function <code>_action ## _tracked</code>, which runs <code>_action</code> under the mutex of
 * <code>LLFS_helper_lock()</code> and then calls <code>LLFS_job_done()</code> for the resource that the field
 * <code>_id_field</code> of the parameters identifies.
 *
 * <code>LLFS_job_done()</code> is called once the mutex is given back, because it can run the close action itself.
 *
 * @param _action the action of the file system helper.
 * @param _resource_type <code>LLFS_RESOURCE_FILE</code> or <code>LLFS_RESOURCE_DIRECTORY</code>.
 * @param _param_type the type of the job parameters of the action.
 * @param _id_field the field of <code>_param_type</code> that holds the file identifier or the directory ID.
 */
#define LLFS_TRACKED_ACTION(_action, _resource_type, _param_type, _id_field)     \
		static void _action ## _tracked(MICROEJ_ASYNC_WORKER_job_t * job) {      \
			int32_t resource_id = ((const _param_type *)job->params)->_id_field; \
			bool locked = LLFS_helper_lock();                                    \
			_action(job);                                                        \
			if (locked) {                                                        \
				LLFS_helper_unlock();                                            \
			}                                                                    \
			LLFS_job_done((_resource_type), resource_id);                        \
		}

#ifdef __cplusplus
}
#endif

#endif // LLFS_RESOURCE_JOBS_H
