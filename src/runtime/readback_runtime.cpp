#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

struct lam_closure {
  void *env;
  lam_closure (*code)(void *, void *, void *);
};

using lam_code = lam_closure (*)(void *, void *, void *);

struct lam_neutral {
  const char *name;
  uint64_t name_len;
  lam_neutral *head;
  lam_closure argument;
};

struct lam_binder {
  lam_code code;
  const char *name;
};

static lam_closure neutral_code(void *env, void *argument_env, void *argument_code);

namespace {

constexpr uint64_t arena_alignment = alignof(max_align_t);

struct alignas(max_align_t) ArenaChunk {
  ArenaChunk *next;
  uint64_t capacity;
  uint64_t used;
};

ArenaChunk *arena_head = nullptr;

void *arena_alloc(uint64_t size) {
  if (size == 0)
    size = 1;

  if (size > UINT64_MAX - (arena_alignment - 1))
    return nullptr;
  uint64_t rounded = (size + arena_alignment - 1) & ~(arena_alignment - 1);

  ArenaChunk *chunk = arena_head;
  if (!chunk || chunk->capacity - chunk->used < rounded) {
    uint64_t capacity = rounded > 65536 ? rounded : 65536;
    if (capacity > UINT64_MAX - sizeof(ArenaChunk))
      return nullptr;
    auto *fresh = static_cast<ArenaChunk *>(malloc(sizeof(ArenaChunk) + capacity));
    if (!fresh)
      return nullptr;

    fresh->next = arena_head;
    fresh->capacity = capacity;
    fresh->used = 0;
    arena_head = fresh;
    chunk = fresh;
  }

  void *result = static_cast<unsigned char *>(static_cast<void *>(chunk + 1)) + chunk->used;
  chunk->used += rounded;
  memset(result, 0, rounded);
  return result;
}

void arena_release() {
  ArenaChunk *chunk = arena_head;
  while (chunk) {
    ArenaChunk *next = chunk->next;
    free(chunk);
    chunk = next;
  }
  arena_head = nullptr;
}

} // namespace

extern "C" void *lam_env_alloc(uint64_t count) {
  if (count > UINT64_MAX / sizeof(lam_closure))
    return nullptr;
  return arena_alloc(count * sizeof(lam_closure));
}

extern "C" lam_closure lam_marker(const char *name, uint64_t length) {
  auto *term = static_cast<lam_neutral *>(arena_alloc(sizeof(lam_neutral)));
  if (!term)
    return {nullptr, nullptr};

  term->name = name;
  term->name_len = length;
  return {term, &neutral_code};
}

static lam_closure neutral_code(void *env, void *argument_env, void *argument_code) {
  auto *term = static_cast<lam_neutral *>(arena_alloc(sizeof(lam_neutral)));
  if (!term)
    return {nullptr, nullptr};

  term->head = static_cast<lam_neutral *>(env);
  term->argument = {argument_env, reinterpret_cast<lam_code>(argument_code)};
  return {term, &neutral_code};
}

namespace {

struct Buffer {
  char *data = nullptr;
  uint64_t size = 0;
  uint64_t capacity = 0;
  bool failed = false;
};

void buffer_append(Buffer *buffer, const char *data, uint64_t length) {
  if (buffer->failed || length == 0)
    return;

  if (length > UINT64_MAX - buffer->size - 1) {
    buffer->failed = true;
    return;
  }

  uint64_t new_size = buffer->size + length;
  uint64_t needed = new_size + 1;
  if (buffer->capacity < needed) {
    uint64_t capacity = buffer->capacity > UINT64_MAX / 2 ? UINT64_MAX : buffer->capacity * 2;
    if (capacity < 16)
      capacity = 16;
    if (capacity < needed)
      capacity = needed;

    auto *grown = static_cast<char *>(realloc(buffer->data, capacity));
    if (!grown) {
      buffer->failed = true;
      return;
    }

    buffer->data = grown;
    buffer->capacity = capacity;
  }

  memcpy(buffer->data + buffer->size, data, length);
  buffer->size = new_size;
}

struct State {
  Buffer out;
  const char **active = nullptr;
  uint64_t active_count = 0;
  uint64_t active_capacity = 0;
  const lam_binder *binders = nullptr;
  uint64_t binder_count = 0;
  const char *const *reserved_names = nullptr;
  uint64_t reserved_count = 0;
};

void buffer_literal(Buffer *buffer, const char *text, uint64_t length) { buffer_append(buffer, text, length); }

bool name_taken(const State *state, const char *candidate) {
  for (uint64_t i = 0; i < state->reserved_count; ++i) {
    if (strcmp(candidate, state->reserved_names[i]) == 0)
      return true;
  }

  for (uint64_t i = 0; i < state->active_count; ++i) {
    if (strcmp(candidate, state->active[i]) == 0)
      return true;
  }

  return false;
}

char *unique_binder(State *state, const char *base) {
  if (!base || base[0] == '\0')
    base = "x";

  uint64_t base_len = strlen(base);
  if (!name_taken(state, base)) {
    auto *copy = static_cast<char *>(arena_alloc(base_len + 1));
    if (!copy)
      return nullptr;
    memcpy(copy, base, base_len + 1);
    return copy;
  }

  for (uint64_t suffix = 1;; ++suffix) {
    uint64_t size = base_len + 32;
    if (size < base_len)
      return nullptr;
    auto *candidate = static_cast<char *>(arena_alloc(size));
    if (!candidate)
      return nullptr;
    snprintf(candidate, size, "%s_%llu", base, static_cast<unsigned long long>(suffix));
    if (!name_taken(state, candidate))
      return candidate;
  }
}

bool active_push(State *state, const char *name) {
  if (state->active_count == state->active_capacity) {
    uint64_t capacity = state->active_capacity ? state->active_capacity * 2 : 16;
    if (capacity < state->active_capacity || capacity > UINT64_MAX / sizeof(const char *))
      return false;
    auto **grown = static_cast<const char **>(arena_alloc(capacity * sizeof(const char *)));
    if (!grown)
      return false;
    if (state->active_count > 0)
      memcpy(grown, state->active, state->active_count * sizeof(const char *));
    state->active = grown;
    state->active_capacity = capacity;
  }
  state->active[state->active_count++] = name;
  return true;
}

void active_pop(State *state) {
  if (state->active_count > 0)
    --state->active_count;
}

const char *binder_name(const State *state, lam_code code) {
  for (uint64_t i = 0; i < state->binder_count; ++i) {
    if (state->binders[i].code == code)
      return state->binders[i].name;
  }
  return "";
}

void render(State *state, lam_closure closure, int precedence);

void render_neutral(State *state, const lam_neutral *term, int precedence) {
  if (term->head == nullptr) {
    buffer_append(&state->out, term->name, term->name_len);
    return;
  }

  if (precedence > 1)
    buffer_literal(&state->out, "(", 1);

  render_neutral(state, term->head, 1);
  buffer_literal(&state->out, " ", 1);
  render(state, term->argument, 2);

  if (precedence > 1)
    buffer_literal(&state->out, ")", 1);
}

void render(State *state, lam_closure closure, int precedence) {
  if (state->out.failed)
    return;

  if (!closure.code) {
    state->out.failed = true;
    return;
  }

  if (closure.code == &neutral_code) {
    render_neutral(state, static_cast<const lam_neutral *>(closure.env), precedence);
    return;
  }

  char *binder = unique_binder(state, binder_name(state, closure.code));
  if (!binder) {
    state->out.failed = true;
    return;
  }
  uint64_t binder_len = strlen(binder);
  if (!active_push(state, binder)) {
    state->out.failed = true;
    return;
  }

  if (precedence > 0)
    buffer_literal(&state->out, "(", 1);
  buffer_literal(&state->out, "lam ", 4);
  buffer_append(&state->out, binder, binder_len);
  buffer_literal(&state->out, ". ", 2);

  lam_closure argument = lam_marker(binder, binder_len);
  if (!argument.code) {
    state->out.failed = true;
    active_pop(state);
    return;
  }
  lam_closure body = closure.code(closure.env, argument.env, reinterpret_cast<void *>(argument.code));
  render(state, body, 0);

  if (precedence > 0)
    buffer_literal(&state->out, ")", 1);
  active_pop(state);
}

} // namespace

extern "C" char *lam_readback(const lam_closure *result, const lam_binder *binders, uint64_t binder_count,
  const char *const *reserved_names, uint64_t reserved_count) {
  State state;
  state.binders = binders;
  state.binder_count = binder_count;
  state.reserved_names = reserved_names;
  state.reserved_count = reserved_count;

  render(&state, *result, 0);

  char *output = nullptr;
  if (!state.out.failed) {
    if (!state.out.data)
      state.out.data = static_cast<char *>(malloc(1));
    if (state.out.data) {
      state.out.data[state.out.size] = '\0';
      output = state.out.data;
    }
  }

  if (!output)
    free(state.out.data);
  arena_release();
  return output;
}
