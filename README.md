![FS](https://shields.microej.com/endpoint?url=https://repository.microej.com/packages/badges/fs_2.json)

# Abstraction Layer File System

# Overview

MicroEJ Low Level API implementation for File System operations.

This module implements the `LLFS_impl` and `LLFS_File_impl` Low Level APIs to provide generic file system operations dispatched asynchronously using the Async Worker. All filesystem operations (path-level and file-level I/O) are executed on a dedicated worker thread, ensuring non-blocking behavior for the MicroEJ application.

The functions called to perform the actual filesystem operations are specific to the target platform and must be implemented by the user. See [Usage section](#usage) for more information.

Here is a list of useful MicroEJ documentation pages:

- [FS Library (`ej.api:fs`)](https://repository.microej.com/modules/ej/api/fs/)
- [File System](https://docs.microej.com/en/latest/VEEPortingGuide/fs.html)
- [LLFS: File System](https://docs.microej.com/en/latest/VEEPortingGuide/appendix/llapi.html#llfs-file-system)

This implementation has a default configuration file, [fs_configuration.h](inc/fs_configuration.h).
If you want to update a configuration, please edit or create the file `veeport_configuration.h`. See [Usage section](#usage) for more information.

# Usage

1. Include these sources in the VEE Port with the method you prefer: a git submodule, a west project, or a copy of the sources.
   - With CMake, set the `target` variable to the CMake target of the VEE Port, then include the [CMakeLists.txt](CMakeLists.txt) of this repository. It adds the sources and the `inc` folder to the target.
   - With Zephyr, declare this repository as a west project. Its [zephyr/module.yml](zephyr/module.yml) declares the Zephyr module `abstractionlayer-fs`, which has no build files. Zephyr gives its folder in `ZEPHYR_ABSTRACTIONLAYER_FS_MODULE_DIR`: include `${ZEPHYR_ABSTRACTIONLAYER_FS_MODULE_DIR}/CMakeLists.txt` from the CMake files of the VEE Port.
2. Implement the filesystem action functions listed in [fs_helper.h](inc/fs_helper.h) by following the functions documentation. These functions are executed on the worker thread. The close actions of files and directories are also executed in the virtual machine task, to close the files and directories of an application that stops. The module runs one action at a time, so the functions need no protection against each other.
3. Configure the implementation by editing or creating the file `veeport_configuration.h`.

# Requirements

- MicroEJ Architecture 8.0 or higher
- MicroEJ FS Library 2.2.0 or higher
- AbstractionLayer-CORE 1.0.0 or higher
- Async Worker C module 0.6.0 or higher (contact us to get it)

# Compatibility

This module depends on the version of the FS Foundation Library: the FS Pack in SDK 5, or the FS Library (`ej.api:fs`) in SDK 6. The following table gives the compatible versions:

| FS ABLA | FS Pack (SDK 5) | FS Library (SDK 6) |
|---------| --------------- | ------------------ |
| 3.0.x   | Not supported   | 2.2.0 or higher    |
| 2.x     | 6.x             | Not supported      |

From FS Library 2.2.0, this module closes the files and directories of an application that stops. With the FS Pack, the Resource Manager closes them. Each module does it alone, so mixing the two lines leaves the files open, or closes them twice, in a Multi-Sandbox VEE Port. See [Migration Guide](#migration-guide).

# Validation

Here is a non-exhaustive list of tested environments:

- VEE Ports:
  - VEEPort-STM32F7508-DK 2.3.3 (FatFS back-end)
  - VEEPort-Zephyr 3.0.0 (Zephyr FS over FatFS back-end)
  - VEEPort-Linux 3.3.1 (LLFS over FS POSIX back-end)
  - A VEE Port for STM32U5G9 with ThreadX (FileX back-end)
- C Modules:
  - AbstractionLayer-CORE 1.0.0
  - FS FileX 1.2.1

# MISRA Compliance

This Abstraction Layer implementation is MISRA-compliant (MISRA C:2012) with some noted exceptions.
It has been verified with Cppcheck v2.19. Here is the list of deviations from MISRA standard:

| Deviation  | Category | Justification                                                                                         |
|:----------:|:--------:|:----------------------------------------------------------------------------------------------------- |
|  Rule 2.3  | Advisory | A type can be defined at API level and not used by the application                                   |
|  Rule 2.5  | Advisory | A macro can be defined at API level and not used by the application                                  |
|  Rule 5.5  | Required | A macro has the same name as the global variable it gives access to, for simplicity of implementation. |
|  Rule 8.4  | Required | Objects defined by macros expanding from external libraries (async_worker, osal)                     |
|  Rule 8.7  | Advisory | Public API functions require external linkage as they are entry points called from Java via SNI      |
|  Rule 11.3 | Required | Cast used by many C framework to factorize code                                                      |
|  Rule 11.4 | Advisory | A string literal path is converted to the `uint8_t *` path buffer type.                              |
|  Rule 11.5 | Advisory | Used for code genericity/abstraction                                                                 |
|  Rule 11.6 | Required | The SNI API identifies a native resource by a `void *`, and the helpers identify a file by an integer. |
|  Rule 11.8 | Required | The SNI and async worker APIs take non-const pointers.                                               |
|  Rule 15.5 | Advisory | Multiple return points are used for early error exits to simplify control flow                       |
|  Rule 18.4 | Advisory | Can be used in configurable C library                                                                |
|  Rule 19.2 | Advisory | Can be useful when designing C library                                                               |
|  Rule 20.1 | Advisory | Extern "C" block wraps includes and code together per coding conventions                             |
|  Rule 20.7 | Required | Macro parameters used in type declarations cannot be parenthesized                                   |
|  Rule 20.9 | Required | The `__has_include` macro is defined by the toolchain.                                               |
|  Rule 20.10| Advisory | Used by MicroEJ architectures                                                                        |
|  Rule 20.12| Advisory | Used by legacy LL APIs C header files automatically generated                                        |
|  Rule 21.6 | Required | Used for printf debugging                                                                            |

# Dependencies

See [Requirements section](#requirements).

# Source

N/A.

# Restrictions

None.

# Migration Guide

## From version 2.x to 3.0.0

- Use the MicroEJ FS Library 2.2.0 or higher. With the FS Pack 6, the Resource Manager and the Core Engine both close the files of a stopped application: keep version 2.x of this module.
- Add `src/LLFS_resource_jobs.c` to the sources of the BSP.
- In the close actions of the file system helper, `LLFS_File_IMPL_close_action()` and `LLFS_IMPL_close_directory_action()`, use only the `params` field of the job. The module also calls these actions in the virtual machine task, with a job that the async worker did not allocate, to close the files and directories of an application that stops.
- With a custom worker (`FS_CUSTOM_WORKER`), set `FS_WORKER_JOB_COUNT` to the job count of this worker. The module refuses with a `RuntimeException` the file and directory jobs that the tracking table of this size cannot hold.

---

_Copyright 2020-2026 MicroEJ Corp. All rights reserved._  
_Use of this source code is governed by a BSD-style license that can be found with this software._  
_Build: 7E4D1F7C._