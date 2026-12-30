#include <stdlib.h>
#include <string.h>

#include "assert.h"
#include "buf.h"

// Allocation failures must report BUF_ERRNO_OOM and leave the buffer intact

static int fail_at = -1;
static int allocs = 0;

static void *failing_realloc(void *ptr, size_t size) {
  allocs++;
  if (allocs == fail_at) return NULL;
  return realloc(ptr, size);
}

static void noop_free(void *ptr) {
  free(ptr);
}

static void test_failed_initial_allocation(void) {
  struct buf subject;
  memset(&subject, 0, sizeof subject);

  buf_set_allocator(failing_realloc, noop_free);
  allocs = 0;
  fail_at = 1;

  ASSERT("Initial allocation fails", buf_append(&subject, "hello", 5) == BUF_ERRNO_OOM);
  ASSERT("Failed initial allocation leaves no allocation", subject.alloc == NULL);
  ASSERT("Failed initial allocation leaves no data", subject.dat == NULL);
  ASSERT("Failed initial allocation leaves zero capacity", subject.cap == 0);
  ASSERT("Failed initial allocation leaves zero length", subject.len == 0);
  ASSERT("OOM error is translated", buf_error(BUF_ERRNO_OOM) != NULL);
  ASSERT("OOM error is human-readable", strcmp(buf_error(BUF_ERRNO_OOM), "Out of memory") == 0);
}

static void test_failed_grow_keeps_state(void) {
  struct buf subject;
  char *alloc_before;
  char *dat_before;
  size_t cap_before;

  memset(&subject, 0, sizeof subject);

  buf_set_allocator(failing_realloc, noop_free);
  allocs = 0;
  fail_at = -1;

  ASSERT("Seed append succeeds", buf_append(&subject, "0123456789", 10) == 0);
  ASSERT("Seed capacity is 32", subject.cap == 32);

  alloc_before = subject.alloc;
  dat_before   = subject.dat;
  cap_before   = subject.cap;
  fail_at      = allocs + 1;

  // 10 + 25 > 32, so the grow path must run and fail
  ASSERT("Grow fails", buf_append(&subject, "abcdefghijklmnopqrstuvwxy", 25) == BUF_ERRNO_OOM);

  ASSERT("Failed grow leaves capacity unchanged", subject.cap == cap_before);
  ASSERT("Failed grow leaves allocation unchanged", subject.alloc == alloc_before);
  ASSERT("Failed grow leaves data pointer unchanged", subject.dat == dat_before);
  ASSERT("Failed grow keeps allocation valid", subject.alloc != NULL);
  ASSERT("Failed grow leaves length unchanged", subject.len == 10);
  ASSERT("Failed grow keeps data intact", memcmp(subject.dat, "0123456789", 10) == 0);

  buf_clear(&subject);
}

static void test_usable_after_failed_grow(void) {
  struct buf subject;
  memset(&subject, 0, sizeof subject);

  buf_set_allocator(failing_realloc, noop_free);
  allocs = 0;
  fail_at = -1;

  ASSERT("Seed append succeeds", buf_append(&subject, "0123456789", 10) == 0);

  fail_at = allocs + 1;
  ASSERT("Grow fails", buf_append(&subject, "abcdefghijklmnopqrstuvwxy", 25) == BUF_ERRNO_OOM);

  fail_at = -1;

  // 10 + 2 <= 32, so this fits in the existing capacity
  ASSERT("Append within capacity succeeds after failed grow", buf_append(&subject, "AB", 2) == 0);
  ASSERT("Data pointer still at allocation start", subject.dat == subject.alloc);
  ASSERT("Capacity still 32", subject.cap == 32);
  ASSERT("Length includes in-place append", subject.len == 12);
  ASSERT("In-place appended data is intact", memcmp(subject.dat, "0123456789AB", 12) == 0);

  // 12 + 24 > 32, so the grow path must run and succeed this time
  ASSERT("Grow succeeds after failed grow", buf_append(&subject, "CDEFGHIJKLMNOPQRSTUVWXYZ", 24) == 0);
  ASSERT("Capacity covers length after grow", subject.cap >= subject.len);
  ASSERT("Length includes grown append", subject.len == 36);
  ASSERT("Full content intact after grow", memcmp(subject.dat, "0123456789ABCDEFGHIJKLMNOPQRSTUVWXYZ", 36) == 0);

  buf_clear(&subject);
}

static void test_get_allocator_returns_hooks(void) {
  void *(*realloc_fn)(void*,size_t);
  void (*free_fn)(void*);

  buf_set_allocator(failing_realloc, noop_free);

  realloc_fn = realloc;
  free_fn    = free;
  buf_get_allocator(NULL, NULL);
  ASSERT("Null out-pointers are ignored", (realloc_fn == realloc) && (free_fn == free));

  buf_get_allocator(&realloc_fn, NULL);
  ASSERT("Getter returns installed realloc hook", realloc_fn == failing_realloc);
  ASSERT("Null free out-pointer is ignored", free_fn == free);

  buf_get_allocator(NULL, &free_fn);
  ASSERT("Getter returns installed free hook", free_fn == noop_free);
  ASSERT("Null realloc out-pointer is ignored", realloc_fn == failing_realloc);

  buf_set_allocator(realloc, free);
  buf_get_allocator(&realloc_fn, &free_fn);
  ASSERT("Getter returns libc realloc", realloc_fn == realloc);
  ASSERT("Getter returns libc free", free_fn == free);

  buf_set_allocator(failing_realloc, noop_free);
  allocs = 0;
  fail_at = -1;
}

int main(int argc, const char *argv[]) {
  (void)argc;
  (void)argv;
  buf_set_allocator(failing_realloc, noop_free);

  RUN(test_failed_initial_allocation);
  RUN(test_failed_grow_keeps_state);
  RUN(test_usable_after_failed_grow);
  RUN(test_get_allocator_returns_hooks);
  return TEST_REPORT();
}
