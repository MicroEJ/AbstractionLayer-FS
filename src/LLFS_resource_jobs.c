/*
 * C
 *
 * Copyright 2026 MicroEJ Corp. All rights reserved.
 * Use of this source code is governed by a BSD-style license that can be found with this software.
 * Build: 7E4D1F7C.
 */

/**
 * @file
 * @brief LLFS native resources: the registration of open files and directories, and the jobs that use them.
 * @author MicroEJ Developer Team
 * @version 3.0.0
 */

/* Includes ------------------------------------------------------------------*/

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include "sni.h"
#include "LLFS_impl.h"
#include "LLFS_resource_jobs.h"
#include "fs_configuration.h"
#include "fs_helper.h"
#include "veeport_errors.h"

#ifdef __cplusplus
extern "C" {
#endif

/**
 * @brief The jobs queued or running in the FS worker for one file or one directory.
 *
 * An entry is free when <code>job_count</code> is 0.
 */
typedef struct {
	int32_t resource_type; /*!< <code>LLFS_RESOURCE_FILE</code> or <code>LLFS_RESOURCE_DIRECTORY</code>. */
	int32_t resource_id; /*!< The file identifier or the directory ID. */
	int32_t job_count; /*!< Number of jobs queued or running for this resource. */
	bool close_pending; /*!< true when the application of this resource stopped: its last job closes it. */
} LLFS_resource_jobs_t;

/* A resource has an entry only while a job uses it, so the table needs one entry per job of the worker. The mutex
 * protects the table: the virtual machine task and the FS worker task both update it. */
static LLFS_resource_jobs_t llfs_resource_jobs[FS_WORKER_JOB_COUNT];
static OSAL_mutex_handle_t llfs_resource_jobs_mutex;
static bool llfs_resource_jobs_ready = false;

static OSAL_mutex_handle_t llfs_helper_mutex;
static bool llfs_helper_mutex_ready = false;

static bool LLFS_job_started(int32_t resource_type, int32_t resource_id);
static void LLFS_close_resource(int32_t resource_type, int32_t resource_id);
static void LLFS_close_resource_now(int32_t resource_type, int32_t resource_id);
static LLFS_resource_jobs_t * LLFS_find_resource_jobs(int32_t resource_type, int32_t resource_id);
static bool LLFS_resource_jobs_lock(void);
static void LLFS_resource_jobs_unlock(void);
static void * LLFS_get_resource(int32_t resource_id);
static SNI_closeFunction LLFS_get_sni_close_function(int32_t resource_type);
static void LLFS_file_sni_close(void *resource);
static void LLFS_directory_sni_close(void *resource);

void LLFS_resource_jobs_initialize(void) {
	// cppcheck-suppress misra-c2012-11.8 // String casts conform to OSAL_mutex_create function definitions.
	OSAL_status_t mutex_status = OSAL_mutex_create((uint8_t *)"MicroEJ FS jobs", &llfs_resource_jobs_mutex);
	if (OSAL_OK == mutex_status) {
		llfs_resource_jobs_ready = true;
	} else {
		VEEPORT_ERRORS_throw_runtime_exception_message(RUNTIME_EXCEPTION_INVALID_STATE,
		                                               "Cannot create the mutex of the FS jobs table (%d)",
		                                               (int)mutex_status);
	}

	// cppcheck-suppress misra-c2012-11.8 // String casts conform to OSAL_mutex_create function definitions.
	mutex_status = OSAL_mutex_create((uint8_t *)"MicroEJ FS helper", &llfs_helper_mutex);
	if (OSAL_OK == mutex_status) {
		llfs_helper_mutex_ready = true;
	} else {
		VEEPORT_ERRORS_throw_runtime_exception_message(RUNTIME_EXCEPTION_INVALID_STATE,
		                                               "Cannot create the mutex of the FS helper (%d)",
		                                               (int)mutex_status);
	}
}

bool LLFS_helper_lock(void) {
	bool locked = false;

	if (llfs_helper_mutex_ready) {
		// cppcheck-suppress misra-c2012-7.2 // OSAL_INFINITE_TIME is defined by the OSAL header.
		OSAL_status_t status = OSAL_mutex_take(&llfs_helper_mutex, OSAL_INFINITE_TIME);
		if (OSAL_OK == status) {
			locked = true;
		} else {
			// cppcheck-suppress [misra-c2012-17.7]: The use of returned values of debug traces is not necessary.
			LLFS_DEBUG_TRACE("Cannot take the mutex of the FS helper [%d]\n", (int)status);
		}
	}
	return locked;
}

void LLFS_helper_unlock(void) {
	OSAL_status_t status = OSAL_mutex_give(&llfs_helper_mutex);
	if (OSAL_OK != status) {
		// cppcheck-suppress [misra-c2012-17.7]: The use of returned values of debug traces is not necessary.
		LLFS_DEBUG_TRACE("Cannot give the mutex of the FS helper [%d]\n", (int)status);
	}
}

MICROEJ_ASYNC_WORKER_status_t LLFS_async_exec_tracked(int32_t resource_type, int32_t resource_id,
                                                      MICROEJ_ASYNC_WORKER_job_t *job,
                                                      MICROEJ_ASYNC_WORKER_action_t action, SNI_callback on_done) {
	MICROEJ_ASYNC_WORKER_status_t status = MICROEJ_ASYNC_WORKER_ERROR;

	if (LLFS_job_started(resource_type, resource_id)) {
		status = MICROEJ_ASYNC_WORKER_async_exec(&fs_worker, job, action, on_done);
		if (MICROEJ_ASYNC_WORKER_OK != status) {
			// The action will not run, so it will not end the tracking.
			LLFS_job_done(resource_type, resource_id);
		}
	} else {
		VEEPORT_ERRORS_throw_runtime_exception(RUNTIME_EXCEPTION_INVALID_STATE);
	}
	return status;
}

void LLFS_job_done(int32_t resource_type, int32_t resource_id) {
	bool close_now = false;

	// When the table cannot be locked, the job stays counted: its resource is never closed rather than closed under a
	// job.
	if (llfs_resource_jobs_ready) {
		if (LLFS_resource_jobs_lock()) {
			LLFS_resource_jobs_t *entry = LLFS_find_resource_jobs(resource_type, resource_id);
			if (NULL != entry) {
				entry->job_count--;
				if ((0 == entry->job_count) && entry->close_pending) {
					entry->close_pending = false;
					close_now = true;
				}
			}
			LLFS_resource_jobs_unlock();
		}
	}

	if (close_now) {
		// The application of this resource stopped while this job was queued or running.
		LLFS_close_resource_now(resource_type, resource_id);
	}
}

int32_t LLFS_register_resource(int32_t resource_type, int32_t resource_id) {
	int32_t result = resource_id;
	int32_t sni_status = SNI_registerResource(LLFS_get_resource(resource_id),
	                                          LLFS_get_sni_close_function(resource_type), NULL);
	if (SNI_OK != sni_status) {
		LLFS_close_resource(resource_type, resource_id);
		VEEPORT_ERRORS_throw_runtime_exception(RUNTIME_EXCEPTION_SNI_INTERNAL_ERROR);
		result = LLFS_NOK;
	}
	return result;
}

void LLFS_unregister_resource(int32_t resource_type, int32_t resource_id) {
	int32_t sni_status = SNI_unregisterResource(LLFS_get_resource(resource_id),
	                                            LLFS_get_sni_close_function(resource_type));
	if (SNI_OK != sni_status) {
		// cppcheck-suppress [misra-c2012-17.7]: The use of returned values of debug traces is not necessary.
		LLFS_DEBUG_TRACE("SNI_unregisterResource failed for %s %d [%d]\n",
		                 (LLFS_RESOURCE_FILE == resource_type) ? "file" : "directory", (int)resource_id,
		                 (int)sni_status);
	}
}

/**
 * @brief Records that a job for a file or a directory is queued in the FS worker.
 *
 * It must be called within the virtual machine task, before the job is queued. When it returns true, it must be
 * followed by one call to <code>LLFS_job_done()</code>, when the job action returns or when the job cannot be queued.
 *
 * @param[in] resource_type <code>LLFS_RESOURCE_FILE</code> or <code>LLFS_RESOURCE_DIRECTORY</code>.
 * @param[in] resource_id the file identifier or the directory ID.
 *
 * @return true when the job is tracked, false when the table is not available or has no free entry.
 */
static bool LLFS_job_started(int32_t resource_type, int32_t resource_id) {
	bool tracked = false;

	if (llfs_resource_jobs_ready) {
		if (LLFS_resource_jobs_lock()) {
			LLFS_resource_jobs_t *entry = LLFS_find_resource_jobs(resource_type, resource_id);
			if (NULL == entry) {
				// Take a free entry.
				for (size_t i = 0u; i < (size_t)FS_WORKER_JOB_COUNT; i++) {
					if ((NULL == entry) && (0 == llfs_resource_jobs[i].job_count)) {
						entry = &llfs_resource_jobs[i];
						entry->resource_type = resource_type;
						entry->resource_id = resource_id;
						entry->close_pending = false;
					}
				}
			}
			if (NULL != entry) {
				entry->job_count++;
				tracked = true;
			} else {
				// cppcheck-suppress [misra-c2012-17.7]: The use of returned values of debug traces is not necessary.
				LLFS_DEBUG_TRACE(
					"Cannot track the job of resource %d: FS_WORKER_JOB_COUNT is lower than the worker jobs\n",
					(int)resource_id);
			}
			LLFS_resource_jobs_unlock();
		}
	}
	return tracked;
}

/**
 * @brief Closes a file or a directory of an application that stops.
 *
 * When no job for it is queued or running in the FS worker, it is closed at once. Otherwise, it is closed in the FS
 * worker when its last job is done, so that the close never runs before a job that a killed thread queued for it.
 *
 * It must be called within the virtual machine task.
 *
 * @param[in] resource_type <code>LLFS_RESOURCE_FILE</code> or <code>LLFS_RESOURCE_DIRECTORY</code>.
 * @param[in] resource_id the file identifier or the directory ID.
 */
static void LLFS_close_resource(int32_t resource_type, int32_t resource_id) {
	// Without the table, no job is tracked, so no job was queued for the resource.
	bool close_now = true;

	if (llfs_resource_jobs_ready) {
		if (LLFS_resource_jobs_lock()) {
			LLFS_resource_jobs_t *entry = LLFS_find_resource_jobs(resource_type, resource_id);
			if (NULL != entry) {
				entry->close_pending = true;
				close_now = false;
			}
			LLFS_resource_jobs_unlock();
		} else {
			// A job may still use the resource: leaving it open is safer than closing it under the job.
			close_now = false;
		}
	}

	if (close_now) {
		// No job uses the resource, and the threads of its stopped application can queue no more.
		LLFS_close_resource_now(resource_type, resource_id);
	}
}

/**
 * @brief Runs the close action of the file system helper for a file or a directory of a stopped application.
 *
 * The job is not allocated by async_worker: the close actions only use its <code>params</code> field.
 *
 * @param[in] resource_type <code>LLFS_RESOURCE_FILE</code> or <code>LLFS_RESOURCE_DIRECTORY</code>.
 * @param[in] resource_id the file identifier or the directory ID.
 */
static void LLFS_close_resource_now(int32_t resource_type, int32_t resource_id) {
	if (LLFS_RESOURCE_FILE == resource_type) {
		FS_worker_param_t params = { .close = { .file_id = resource_id } };
		MICROEJ_ASYNC_WORKER_job_t job = { .params = &params };

		bool locked = LLFS_helper_lock();
		LLFS_File_IMPL_close_action(&job);
		if (locked) {
			LLFS_helper_unlock();
		}
		if (LLFS_NOK == params.close.result) {
			// No Java caller to report the error to.
			// cppcheck-suppress [misra-c2012-17.7]: The use of returned values of debug traces is not necessary.
			LLFS_DEBUG_TRACE("Failed to close file %d of a stopped application [%d]\n", (int)resource_id,
			                 (int)params.close.error_code);
		}
	} else {
		FS_worker_param_t params = { .close_directory = { .directory_ID = resource_id } };
		MICROEJ_ASYNC_WORKER_job_t job = { .params = &params };

		bool locked = LLFS_helper_lock();
		LLFS_IMPL_close_directory_action(&job);
		if (locked) {
			LLFS_helper_unlock();
		}
		if (LLFS_NOK == params.close_directory.result) {
			// No Java caller to report the error to.
			// cppcheck-suppress [misra-c2012-17.7]: The use of returned values of debug traces is not necessary.
			LLFS_DEBUG_TRACE("Failed to close directory %d of a stopped application\n", (int)resource_id);
		}
	}
}

/**
 * @brief Returns the entry of the tracking table for a resource that has jobs queued or running.
 *
 * @warning The caller must hold <code>llfs_resource_jobs_mutex</code>.
 *
 * @param[in] resource_type <code>LLFS_RESOURCE_FILE</code> or <code>LLFS_RESOURCE_DIRECTORY</code>.
 * @param[in] resource_id the file identifier or the directory ID.
 *
 * @return the entry, or NULL when no job uses the resource.
 */
static LLFS_resource_jobs_t * LLFS_find_resource_jobs(int32_t resource_type, int32_t resource_id) {
	LLFS_resource_jobs_t *found = NULL;

	for (size_t i = 0u; i < (size_t)FS_WORKER_JOB_COUNT; i++) {
		const LLFS_resource_jobs_t *entry = &llfs_resource_jobs[i];
		if ((NULL == found) && (0 < entry->job_count) && (resource_type == entry->resource_type)
		    && (resource_id == entry->resource_id)) {
			found = &llfs_resource_jobs[i];
		}
	}
	return found;
}

/**
 * @brief Takes the mutex of the tracking table.
 *
 * @return true when the mutex is taken. When it returns false, the caller must neither touch the table nor call
 * <code>LLFS_resource_jobs_unlock()</code>.
 */
static bool LLFS_resource_jobs_lock(void) {
	bool locked = false;

	// cppcheck-suppress misra-c2012-7.2 // OSAL_INFINITE_TIME is defined by the OSAL header.
	OSAL_status_t status = OSAL_mutex_take(&llfs_resource_jobs_mutex, OSAL_INFINITE_TIME);
	if (OSAL_OK == status) {
		locked = true;
	} else {
		// cppcheck-suppress [misra-c2012-17.7]: The use of returned values of debug traces is not necessary.
		LLFS_DEBUG_TRACE("Cannot take the mutex of the FS jobs table [%d]\n", (int)status);
	}
	return locked;
}

/**
 * @brief Gives back the mutex of the tracking table.
 */
static void LLFS_resource_jobs_unlock(void) {
	OSAL_status_t status = OSAL_mutex_give(&llfs_resource_jobs_mutex);
	if (OSAL_OK != status) {
		// cppcheck-suppress [misra-c2012-17.7]: The use of returned values of debug traces is not necessary.
		LLFS_DEBUG_TRACE("Cannot give the mutex of the FS jobs table [%d]\n", (int)status);
	}
}

/**
 * @brief Converts a file identifier or a directory ID to the native resource registered for it.
 *
 * @param[in] resource_id the file identifier or the directory ID.
 *
 * @return the native resource.
 */
static void * LLFS_get_resource(int32_t resource_id) {
	// cppcheck-suppress misra-c2012-11.6 // The SNI API identifies a native resource by a void pointer.
	return (void *)(intptr_t)resource_id;
}

/**
 * @brief Returns the <code>SNI_closeFunction</code> registered for a resource type.
 *
 * @param[in] resource_type <code>LLFS_RESOURCE_FILE</code> or <code>LLFS_RESOURCE_DIRECTORY</code>.
 *
 * @return the close function of the resource type.
 */
static SNI_closeFunction LLFS_get_sni_close_function(int32_t resource_type) {
	return (LLFS_RESOURCE_FILE == resource_type) ? LLFS_file_sni_close : LLFS_directory_sni_close;
}

/**
 * @brief The <code>SNI_closeFunction</code> of a file, which the Core Engine calls when the application that opened
 * the file stops.
 *
 * @param[in] resource the native resource of the file.
 */
static void LLFS_file_sni_close(void *resource) {
	// cppcheck-suppress misra-c2012-11.6 // The SNI API identifies a native resource by a void pointer.
	LLFS_close_resource(LLFS_RESOURCE_FILE, (int32_t)(intptr_t)resource);
}

/**
 * @brief The <code>SNI_closeFunction</code> of a directory, which the Core Engine calls when the application that
 * opened the directory stops.
 *
 * @param[in] resource the native resource of the directory.
 */
static void LLFS_directory_sni_close(void *resource) {
	// cppcheck-suppress misra-c2012-11.6 // The SNI API identifies a native resource by a void pointer.
	LLFS_close_resource(LLFS_RESOURCE_DIRECTORY, (int32_t)(intptr_t)resource);
}

#ifdef __cplusplus
}
#endif
