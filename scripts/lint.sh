#!/usr/bin/env bash
# Run the same static checks as the GitHub workflow cpp-lint.yml.
# Missing tools are reported and fail the check.
#
# Options:
#   --fix    apply clang-format in place instead of only checking
#   --tidy   additionally run clang-tidy (informational only, as in CI)
#
# Usage:
#   ./scripts/lint.sh
#   ./scripts/lint.sh --fix

. "$(dirname "${BASH_SOURCE[0]}")/_common.sh"

fix=0
tidy=0
while [ $# -gt 0 ]; do
  case "$1" in
    --fix) fix=1 ;;
    --tidy) tidy=1 ;;
    -h | --help) show_help; exit 0 ;;
    *) bad_option "$1" ;;
  esac
  shift
done

initialize_lint_tools
cd "$REPO_ROOT"
failed=()
missing=()

if have clang-format; then
  format_files=()
  while IFS= read -r -d '' file; do format_files+=("$file"); done < <(
    find src test -path src/generated -prune -o \
      -type f \( -name '*.cpp' -o -name '*.h' -o -name '*.hpp' \) -print0
  )
  if [ "$fix" = 1 ]; then
    write_step 'clang-format (fix)'
    clang-format -i --style=file "${format_files[@]}" || failed+=(clang-format)
  else
    write_step 'clang-format (check)'
    bad_files=()
    for file in "${format_files[@]}"; do
      clang-format --dry-run --Werror --style=file "$file" >/dev/null 2>&1 || bad_files+=("$file")
    done
    if [ ${#bad_files[@]} -gt 0 ]; then
      write_warn "Formatting issues in ${#bad_files[@]} files: ${bad_files[*]}"
      failed+=(clang-format)
    fi
  fi
else
  missing+=(clang-format)
fi

# Without the Arduino/ESP-IDF include paths clang-tidy only reports missing headers, so it is opt-in.
if [ "$tidy" = 1 ]; then
  if have clang-tidy; then
    write_step 'clang-tidy (informational)'
    while IFS= read -r -d '' file; do
      clang-tidy --quiet --config-file=.clang-tidy "$file" 2>/dev/null </dev/null |
        grep -E 'warning:|error:' || true
    done < <(find src -path src/generated -prune -o -type f -name '*.cpp' -print0)
  else
    missing+=(clang-tidy)
  fi
fi

if have cppcheck; then
  write_step 'cppcheck'
  # check.cppcheck defines the source paths and needs its build dir to exist.
  mkdir -p check-cppcheck-build-dir
  cppcheck --project=check.cppcheck --error-exitcode=1 \
    --enable=warning,style,performance,portability \
    --suppress=missingIncludeSystem --suppress=unmatchedSuppression --inline-suppr --quiet ||
    failed+=(cppcheck)
else
  missing+=(cppcheck)
fi

if have cpplint; then
  write_step 'cpplint'
  find src -path src/generated -prune -o -type f \( -name '*.cpp' -o -name '*.h' \) -print0 |
    xargs -0 cpplint --quiet --config=.cpplint || failed+=(cpplint)
else
  missing+=(cpplint)
fi

if [ ${#missing[@]} -gt 0 ]; then
  write_warn "Not installed: ${missing[*]}. See scripts/setup.sh."
  failed+=("${missing[@]}")
fi
if [ ${#failed[@]} -gt 0 ]; then
  write_fail "Lint failed: ${failed[*]}"
  exit 1
fi
write_ok 'Lint passed'
