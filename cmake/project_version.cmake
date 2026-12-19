# Firmware version for PROJECT_VER: the VERSION file; when git state can be read, plus the
# commit for any build other than the clean commit that last changed VERSION (the bump)

# Sets out_var to the version string of the project in source_dir
function(treadlink_project_version out_var source_dir)
  _read_version_file(version "${source_dir}")
  _read_git_state(git "${source_dir}")
  if(git_ok)
    _compose_version(version "${version}" git)
  endif()
  set(${out_var} "${version}" PARENT_SCOPE)
endfunction()

# Sets out_var to the version in source_dir/VERSION; stops the configuration unless the
# whole file is one MAJOR.MINOR.PATCH line of at most 16 characters, so with -g<sha7>-dirty
# it fits the 31 characters ESP-IDF stores
function(_read_version_file out_var source_dir)
  file(READ "${source_dir}/VERSION" version)
  string(REGEX REPLACE "\r?\n$" "" version "${version}")
  string(LENGTH "${version}" length)
  if(NOT version MATCHES "^[0-9]+\\.[0-9]+\\.[0-9]+$" OR length GREATER 16)
    message(FATAL_ERROR
      "VERSION must hold MAJOR.MINOR.PATCH of at most 16 characters, got '${version}'")
  endif()
  set(${out_var} "${version}" PARENT_SCOPE)
endfunction()

# Sets <prefix>_head, <prefix>_last_version_change, <prefix>_shallow and <prefix>_changes
# in the caller from git in source_dir, and <prefix>_ok to whether git was found and every
# query succeeded
function(_read_git_state prefix source_dir)
  set(${prefix}_ok FALSE PARENT_SCOPE)
  find_package(Git QUIET)
  if(NOT GIT_FOUND)
    message(WARNING "git not found; the firmware version is VERSION alone")
    return()
  endif()
  set(git_failed FALSE)
  _run_git(head "${source_dir}" rev-parse HEAD)
  if(git_failed)
    return()
  endif()
  _run_git(last_version_change "${source_dir}" log -1 --format=%H -- VERSION)
  _run_git(shallow "${source_dir}" rev-parse --is-shallow-repository)
  _run_git(changes "${source_dir}" status --porcelain --untracked-files=normal)
  if(git_failed)
    return()
  endif()
  set(${prefix}_head "${head}" PARENT_SCOPE)
  set(${prefix}_last_version_change "${last_version_change}" PARENT_SCOPE)
  set(${prefix}_shallow "${shallow}" PARENT_SCOPE)
  set(${prefix}_changes "${changes}" PARENT_SCOPE)
  set(${prefix}_ok TRUE PARENT_SCOPE)
endfunction()

# Runs git in source_dir with the remaining arguments and sets out_var to its trimmed output;
# on failure warns with the command and its error and sets git_failed in the caller
function(_run_git out_var source_dir)
  execute_process(
    COMMAND "${GIT_EXECUTABLE}" ${ARGN}
    WORKING_DIRECTORY "${source_dir}"
    RESULT_VARIABLE exit_code
    OUTPUT_VARIABLE output
    ERROR_VARIABLE error
    OUTPUT_STRIP_TRAILING_WHITESPACE
    ERROR_STRIP_TRAILING_WHITESPACE)
  if(NOT exit_code EQUAL 0)
    string(JOIN " " command ${ARGN})
    message(WARNING "git ${command} failed (${error}); the firmware version is VERSION alone")
    set(git_failed TRUE PARENT_SCOPE)
  endif()
  set(${out_var} "${output}" PARENT_SCOPE)
endfunction()

# Sets out_var to version alone for the clean bump commit, else to version-g<sha7>, with
# -dirty for local changes; git is the prefix of the state set by _read_git_state. A shallow
# clone shows its oldest commit as adding VERSION, so it cannot prove a bump
function(_compose_version out_var version git)
  set(head "${${git}_head}")
  set(changes "${${git}_changes}")
  if("${head}" STREQUAL "${${git}_last_version_change}" AND "${${git}_shallow}" STREQUAL "false"
     AND "${changes}" STREQUAL "")
    set(${out_var} "${version}" PARENT_SCOPE)
    return()
  endif()
  string(SUBSTRING "${head}" 0 7 short_head)
  set(result "${version}-g${short_head}")
  if(NOT "${changes}" STREQUAL "")
    string(APPEND result "-dirty")
  endif()
  set(${out_var} "${result}" PARENT_SCOPE)
endfunction()
