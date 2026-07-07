/// @file
/// @brief type-generic dynamically expanding single-ended stack
/// @ingroup cgraph_utils
///

/// This implements a generic stack in C17 which is as close to the dynamically
/// expanding vectors and the like in C++ as possible.

/// WARNING: There are a few things users should be aware of:
///
/// 1. As this is C17 code, there are no object constructors or default
/// initialization of memory.  This means that if you allocate a
/// `STACK(mytype) value;` then it will not be a valid value.  You must
/// explicitly initialize every `STACK(mytype)` object by setting fields to
/// 0:
///
///      STACK(mytype) a_stack = {0};
///
/// If you allocate a pointer, you can initialize it with a pointer to
/// zero-filled allocated memory, e.g.:
///      typedef STACK(mytype) mytype_stack_t;
///      ...
///      mytype_stack_t *stack_ptr = gv_alloc(sizeof(mytype_stack_t));
///
/// 2. The preceding point illustrates that you likely want to use `typedef`
///    to create an alias for any `STACK(mytype)` which you use, unless all
///    uses are contained within a single code block or function.
///    Each instance of the term `STACK(mytype)` refers to a new unique
///    generic `struct`, and thus is incompatible with types declared
///    anywhere else.  Using a `typedef` makes it possible to pass stacks
///    around the program
///
/// 3. As there are also no object destructors, you should explicitly free
///    memory allocated by the `STACK` when you are done using it, with
///      STACK_FREE(&a_stack);
///      STACK_FREE(stack_ptr)
///    When the stack is first created, it has not yet allocated memory for
///    any items, so it is safe to just drop it if it is unused.

/// The code in this header is structured as a public API made up of macros that
/// do as little as possible before handing off to internal functions.
///
/// If you are familiar with the concept of a dynamically expanding array like
/// C++’s `std::vector`, the only things that will likely throw you off are:
///   1. The genericity of `STACK` is implemented through a `union` that
///      overlaps the `base` member of a `gv_stack_t_` (a generic stack core)
///      with a typed pointer. This design involves the public macros dealing in
///      the `STACK(foo)` type while the private functions deal in
///      `gv_stack_t_`s.
///
/// Some general terminology you may see in function/macro names:
///   base – the start of heap-allocated array of items
///   dtor – destructor
///   item – a stack element
///   slot – an item-sized space in the stack, offset recorded from base
///
/// Unlike the more general list declared in list.h, we only append and remove
/// from the tail of the stack, so the first item is always at element 0 of the
/// array pointed to by base.
///
/// Some unorthodox idioms you may see used in this file:
///   • `(void)(foo == bar)` as a way to force the compiler to type-check that
///     `foo` and `bar` have compatible types. This is the best we can do for
///     pointer compatibility checks without `typeof`.
///   • `(void)(sizeof(foo) == sizeof(bar) ? (void)0 : (void)(…,abort())` as an
///     even weaker version of the above, for when we need to delay a check to
///     runtime instead of compile-time. This is a very unreliable check for
///     `foo` and `bar` being the same type, so should be avoided wherever
///     possible.

/// Note that things may break if any macro parameters have side-effects,
/// or refer to the stack being modified.  Note however, that:
///   • Currently, non-stack parameters (e.g., `item`, `index`) are
///     evaluated *before* any modification is done, but best to avoid
///     future risks.
///   • Parameters referring to the stack are often evaluated multiple times,
///     so pre-evaluating any expressions into a single variable is a good idea.
///
/// *** In particular, note that: internal stack references returned by
/// operations (such as `STACK_BACK`) will probably be invalidated by any
/// operation modifying the stack.

#pragma once

#include <assert.h>
#include <stdbool.h>
#include <stdint.h>
#include <string.h>
#include <util/stack-private.h>

#ifdef __cplusplus
extern "C" {
#endif

static_assert(offsetof(gv_stack_t_, base) == 0,
              "STACK(<type>).base and STACK(<type>).impl.base "
              "will not alias each other");

/// stack data structure
///
/// Typical usage:
///
///   STACK(int) my_int_stack = {0};
#define STACK(type)                                                            \
  struct {                                                                     \
    union {                                                                    \
      type *base;                                                              \
      gv_stack_t_ impl;                                                        \
    }; /**< backing storage */                                                 \
    void (*dtor)(type); /**< optional destructor */                            \
    type scratch;       /**< temporary space for storing off-list items */     \
  }

/// sentinel value to indicate you want `free` to be used as a stack destructor
///
/// Sample usage:
///
///   STACK(char *) my_strings = {.dtor = STACK_DTOR_FREE};
#define STACK_DTOR_FREE ((void *)1)

/// get the number of elements in a stack
///
/// You can think of this macro as having the C type:
///
///   size_t STACK_SIZE(const STACK(<type>) *stack);
///
/// @param stack Stack to inspect
/// @return Size of the stack
#define STACK_SIZE(stack)                                                      \
  gv_stack_size_(&(stack)->impl, sizeof((stack)->scratch))

/// does this stack contain no elements?
///
/// You can think of this macro as having the C type:
///
///   bool STACK_IS_EMPTY(const STACK(<type>) *stack);
///
/// @param stack Stack to inspect
/// @return True if the stack is empty
#define STACK_IS_EMPTY(stack) (gv_stack_is_empty_(&(stack)->impl))

/// Try to add a new item to the top/back/end of a stack,
/// without allocating more space.
///
/// You can think of this macro as having the C type:
///
///   bool STACK_TRY_APPEND(STACK(<type>) *stack, <type> item);
///
/// @param stack Stack to operate on
/// @param item Item to push
/// @return True if the push succeeded
#define STACK_TRY_APPEND(stack, ...)                                           \
  (gv_stack_has_capacity_(&((stack)->impl)) &&                                 \
   ((stack)->base[gv_stack_append_and_return_new_slot_(                        \
        &(stack)->impl, sizeof((stack)->scratch))] = (__VA_ARGS__),            \
    true))

/// add an item to the top/end/back of a stack
///
/// You can think of this macro as having the C type:
///
///   void STACK_APPEND(STACK(<type>) *stack, <type> item);
///
/// This macro succeeds or exits on out-of-memory; it never return failure.
///
/// @param stack Stack to operate on
/// @param item Element to append
#define STACK_APPEND(stack, ...)                                               \
  do {                                                                         \
    if (gv_stack_has_capacity_(&((stack)->impl))) {                            \
      /* fast path */                                                          \
      size_t last_idx = gv_stack_append_and_return_new_slot_(                  \
          &(stack)->impl, sizeof((stack)->scratch));                           \
      (stack)->base[last_idx] = (__VA_ARGS__);                                 \
    } else {                                                                   \
      /* slow path -- getting a slot may change item, so copy it first */      \
      (stack)->scratch = (__VA_ARGS__);                                        \
      size_t last_idx = gv_stack_append_and_return_new_slot_(                  \
          &(stack)->impl, sizeof((stack)->scratch));                           \
      (stack)->base[last_idx] = (stack)->scratch;                              \
    }                                                                          \
  } while (0);

/// retrieve a pointer to the last item in a stack
///
/// You can think of this macro as having one of the C types:
///
///   <type> *STACK_BACK(STACK(<type>) *stack);
///   const <type> *STACK_BACK(const STACK(<type>) *stack);
///
/// @param stack Stack to operate on
/// @return Pointer to the last item in the stack
#define STACK_BACK(stack)                                                      \
  (&(stack)->base[GV_STACK_BACK_IDX_(&(stack)->impl, sizeof((stack)->scratch))])

/// update the value of an item in the stack
///
/// You can think of this macro as having the C type:
///
///   void STACK_SET(STACK(<type>) *stack, size_t index, <type> item);
///
/// @param stack Stack to operate on
/// @param index Index of item to update
/// @param item New value to set
#define STACK_SET(stack, index, ...)                                           \
  do {                                                                         \
    const size_t slot_ = (size_t)(index);                                      \
    assert(                                                                    \
        GV_STACK_INDEX_IN_BOUNDS_((stack), slot_, sizeof((stack)->scratch)));  \
    GV_STACK_DTOR_((stack), slot_);                                            \
    (stack)->base[slot_] = (__VA_ARGS__);                                      \
  } while (0)

/// retrieve an item from a stack
///
/// You can think of this macro as having the C type:
///
///   <type> STACK_GET(const STACK(<type>) *stack, size_t index);
///
/// @param stack Stack to operate on
/// @param index Item index to get
/// @return Item at the given index
#define STACK_GET(stack, index)                                                \
  (assert(                                                                     \
       GV_STACK_INDEX_IN_BOUNDS_((stack), index, sizeof((stack)->scratch))),   \
   (stack)->base[(index)])

/// remove all items from a stack
///
/// You can think of this macro as having the C type:
///
///   void STACK_CLEAR(STACK(<type>) *stack);
///
/// @param stack Stack to clear
#define STACK_CLEAR(stack)                                                     \
  do {                                                                         \
    if (GV_STACK_HAS_DTOR_(stack)) {                                           \
      for (size_t i_ = 0; i_ < STACK_SIZE(stack); ++i_) {                      \
        const size_t slot_ = i_;                                               \
        GV_STACK_DTOR_((stack), slot_);                                        \
      }                                                                        \
    };                                                                         \
    gv_stack_clear_(&(stack)->impl, sizeof((stack)->scratch));                 \
  } while (0)

/// reserve space for new items in a stack
///
/// You can think of this macro as having the C type:
///
///   void STACK_RESERVE(STACK(<type>) *stack, size_t capacity);
///
/// @param stack Stack to operate on
/// @param capacity Total number of item slots to make available
#define STACK_RESERVE(stack, capacity)                                         \
  gv_stack_reserve_(&(stack)->impl, capacity, sizeof((stack)->scratch))

/// sort a stack
///
/// You can think of this macro as having the C type:
///
///   void STACK_SORT(STACK(<type>) *stack,
///                      int (*cmp)(const void *a, const void *b));
///
/// @param stack Stack to operate on
/// @param cmp How to compare two stack items
#define STACK_SORT(stack, cmp)                                                 \
  gv_stack_sort_(&(stack)->impl, (cmp), sizeof((stack)->scratch))

/// reverse the item order of a stack
///
/// You can think of this macro as having the C type:
///
///   void STACK_REVERSE(STACK(<type>) *stack);
///
/// @param stack Stack to operate on
#define STACK_REVERSE(stack)                                                   \
  gv_stack_reverse_(&(stack)->impl, sizeof((stack)->scratch))

/// free resources associated with a stack
///
/// You can think of this macro as having the C type:
///
///   void STACK_FREE(STACK(<type>) *stack);
///
/// After a call to this function, the stack is empty and may be reused.
///
/// @param stack Stack to free
#define STACK_FREE(stack)                                                      \
  do {                                                                         \
    STACK_CLEAR(stack);                                                        \
    gv_stack_free_(&(stack)->impl);                                            \
  } while (0)

/// Push an item on the top/end/back of the stack.
/// (Alias for `STACK_APPEND`)
///
/// You can think of this macro as having the C type:
///
///   void STACK_PUSH_BACK(STACK(<type>) *stack, <type> item);
///
/// @param stack Stack to operate on
/// @param item Item to append
#define STACK_PUSH_BACK(stack, ...) STACK_APPEND((stack), (__VA_ARGS__))

/// Remove and return the top/last item pushed on a stack.
///
/// You can think of this macro as having the C type:
///
///   <type> STACK_POP_BACK(STACK(<type>) *stack);
///
/// @param stack Stack to operate on
/// @return Popped item
#define STACK_POP_BACK(stack)                                                  \
  (gv_stack_pop_back_(&(stack)->impl, &(stack)->scratch,                       \
                      sizeof((stack)->scratch)),                               \
   (stack)->scratch)

/// Remove the top/back/last item of a stack.
///
/// You can think of this macro as having the C type:
///
///   void STACK_DROP_BACK(STACK(<type>) *stack);
///
/// This can be used to pop the last element when the caller does not need the
/// popped item.
///
/// @param stack Stack to operate on
#define STACK_DROP_BACK(stack)                                                 \
  GV_STACK_DROP_BACK_(&(stack)->impl, sizeof((stack)->scratch))

#ifdef __cplusplus
}
#endif
