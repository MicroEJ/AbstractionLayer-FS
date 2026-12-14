# Changelog
All notable changes to this project will be documented in this file.

The format is based on [Keep a Changelog](https://keepachangelog.com/en/1.0.0/),
and this project adheres to [Semantic Versioning](https://semver.org/spec/v2.0.0.html).

## [3.0.0] - 2026-12-11

### Added

- Add a `CMakeLists.txt` that adds the sources to the CMake target of the VEE Port, and a `zephyr/module.yml` for a Zephyr VEE Port. A VEE Port can use this repository as a git submodule or a west project.
- Add the native resource code of files and directories in `LLFS_resource_jobs.c`. Migration: add `LLFS_resource_jobs.c` to the sources of the BSP.

### Changed

- Close the files and directories of an application when it stops, as MicroEJ FS Library 2.2.0 requires. Migration: use MicroEJ FS Library 2.2.0 or higher.
- Run the close actions of the file system helper with a job that the async worker did not allocate, to close the files and directories of a stopped application. Migration: use only the `params` field of the job in these actions.
- Run one action of the file system helper at a time, so that a close action that runs in the virtual machine task never runs at the same time as another action.

## [2.4.0] - 2026-12-02

### Changed

- Move the C sources from `src/main/c` to the `inc` and `src` folders at the root of the repository.
- Record the MISRA C:2012 deviation of the debug trace in `LLFS_set_path_param()`.

## [2.3.0] - 2026-11-04

### Added

- Reject the identifier of a closed file in the file natives with an `IOException` (code `LLFS_CAUGHT_EXCEPTION_CLOSED_FILE`).

### Changed

- Update the Async Worker dependency to version 0.6.0.

### Fixed

- Fix the file operations that stop working after repeated errors when reading the file pointer.

## [2.2.1] - 2026-08-19

### Changed

- Fix LLFS_errors.h header version

## [2.2.0] - 2026-08-19

### Changed

- Remove the ``error_message`` field in ``fs_helper.h``, in favor of error codes defined in ``LLFS_errors.h``.
- Refactor the project structure according to latest C Modules organization.
- Record the MISRA C:2012 deviations of the module in ``cppcheck/suppressions.conf``.
- Make ``LLFS_set_path_param`` more generic:
  - Can now be called from C code as well, not only from Managed Code.
  - Can be configured with ``FS_PATH_PREFIX``.

### Fixed

- Make the sources MISRA C:2012 compliant.

## [2.1.2] - 2025-04-09

### Added

- Add a mechanism to allow the C module configuration without the need to modify `fs_configuration.h`. This centralizes the user configuration in the `veeport_configuration.h` file.

### Changed

- Apply Uncrustify code formatting.  

## [2.1.1] - 2023-04-26

### Fixed

  - Make the CCO MISRA C:2012 compliant.
  - CCO build type skeleton.

## [2.1.0] - 2022-06-16

### Changed

  - Change license terms to MicroEJ Corp. BSD-style license.

## [2.0.1] - 2022-04-13

### Fixed

  - Fix compiler errors with strict compiler flags

## [2.0.0] - 2021-04-27

### Added

  - Implement seek, get file pointer, set length and length with fd actions.
  - Remove skip action.
 
## [1.2.0] - 2021-02-15

### Changed
 
  - fs-generic cco: add support for custom worker

### Fixed

  - Add missing inclusion of microej_async_worker.h and LLFS_impl.h in fs_helper.h

### Added

  - Add an optional llfs_init() function macro to define the initialization function of the file system stack.

## [1.1.0] - 2020-05-27

### Added

  - Add native flush implementation
  - Fix compilation warning/error: no value returned for non-void function.

### Fixed

  - M0074FS-148: Fix CCO-FS-GENERIC after sni.h fix 

## [1.0.1] - 2020-01-30

### Fixed

  - M0074FS-146: Read may throw an exception on EOF

## [1.0.0] - 2019-10-15

### Added

  - Initial revision, extracted from CCO-FS-Posix.

---

_Copyright 2019-2026 MicroEJ Corp. All rights reserved._  
_Use of this source code is governed by a BSD-style license that can be found with this software._  
_Build: 7E4D1F7C_
