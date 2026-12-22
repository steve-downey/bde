# `bsl::optional<T&>`: decisions and open questions

These are working notes for the branch `optional-reference`.
They record what has been decided about an optional reference in BDE, what is only proposed, and what is still open.
This is work for BDE, and not a proposal for the C++ standard.

Each section is one question, headed by a short name that other notes can link to.
**Decided by** says whose ruling an entry is; "nobody yet" means the entry is a proposal or an observation.

**Read against:** BDE `f81af67d7f`, and libstdc++ 16.2.1.

## What the branch contains

| Commit | What it does |
| --- | --- |
| Do not move from the referent of an expiring optional reference | The fix described in [accidental-cpp26](#accidental-cpp26), with test case 32. It stands on its own. |
| Add `bsl::optional<T&>`, which refers and never owns | The specialization, in `bslstl_optional.h`, with test case 33. |
| Regenerate `bslstl_optional_cpp03.h` | The generated header, for the two commits together: see [generated-cpp03-header](#generated-cpp03-header). |
| These notes | This directory. It is not meant to go upstream. |

Everything is in `groups/bsl/bslstl/bslstl_optional.h` and its test driver.
[`owning_reference.example.cpp`](owning_reference.example.cpp) is the example that [reference-allocator-awareness](#reference-allocator-awareness) relies on.

## accidental-cpp26

**Question.** What does BDE do today with an optional reference?

**Status.** Established by test.
The fix is on this branch; whether it goes upstream ahead of the rest is [guard-landing-order](#guard-landing-order).

**Decided by.** Nobody yet.

`bsl::optional<T>` derives from `std::optional<T>` when `T` is not allocator-aware, and `UsesBslmaAllocator<T&>` is `false`.
So once the standard library has `std::optional<T&>`, `bsl::optional<T&>` compiles without anyone having written it.

**When it starts.**

| Standard library | `std::optional<T&>` |
| --- | --- |
| libstdc++ 15.2 and earlier | no, in any mode |
| libstdc++ 16 | yes, under `-std=c++26` only |
| libstdc++ 17, trunk | the same |
| libc++ 24, trunk | yes, under `-std=c++26`; earlier releases were not checked |

The test is `__cpp_lib_optional >= 202506L`.
What counts is the library and not the compiler: Clang using libstdc++ 16 gets it too.
16.2.1 and a 16.0.1 snapshot of March 2026 were tested; that 16.1 has it is inferred from the two.

**What goes wrong.**

1. A conversion from an expiring `std::optional<T&>` to `bsl::optional<T>` moves from the referent, an object that neither optional owns.
   `std::optional<T>` copies in the same place.
   For an allocator-aware `T` this happens on construction, on allocator-extended construction, and on assignment.
   For a `T` that does not allocate it happens on assignment; construction goes to `std::optional`'s own constructor and copies.
2. `transform` with a generic callable on an expiring `bsl::optional<T&>` hands it an rvalue, and the callable takes from the referent.
3. The accidental `bsl::optional<T&>` cannot be made from an lvalue `bsl::optional<T>` when `T` is allocator-aware, which is the main use for one.

The first needs no `bsl::optional<T&>` in the program.
Code that only uses `std::optional<T&>` and passes one to an interface taking `bsl::optional<T>` is enough.

**Why tests would miss it.** For `bsl::string`, the move takes the buffer only when the two allocators are equal.
When they differ it is carried out as a copy, and the referent survives.
A test that passes a `bslma::TestAllocator`, as a careful BDE test does, sees the correct answer; production code on the default allocator does not.
The component's existing 31 test cases all pass in C++26 with the defect present.

**The cause.** Access, then move: `emplace(std::move(*rhs))`.
That skips the one place that knows whether the optional owns what it holds.
[P2047R7](https://open-std.org/JTC1/SC22/WG21/docs/papers/2024/p2047r7.html) specifies the same thing: its construction and assignment from `optional<U>&&` use `std::move(*rhs)`, which takes from the referent when `U` is a reference.
It was written before `optional<T&>` was adopted, and `*std::move(rhs)` corrects it.
`boost::optional<T&>` had the same defect.

**The fix.**

- The nine converting moves cast to `t_ANY_TYPE&&`, which collapses to an lvalue when the source held a reference.
- The primary template asserts that its argument is not a reference, so the accident becomes an error.

Test case 32 uses types that record being moved from, with the default allocator on both sides.
Against the unpatched header it fails 14 checks, on GCC 16.2 in C++26.

## guard-landing-order

**Question.** Does the fix in [accidental-cpp26](#accidental-cpp26) go to BDE by itself, ahead of the specialization?

**Status.** OPEN.
Recommended: yes.

**Decided by.** Nobody yet.

**Why.** It is small, it changes nothing for code that compiles today in C++23 and earlier, and the defect is live for anyone who builds against libstdc++ 16 as C++26.
The specialization needs review that the fix does not.
The first commit on this branch was made so that it can be taken alone.

**What it would still need.** `bslstl_optional_cpp03.h` regenerated for that commit alone: see [generated-cpp03-header](#generated-cpp03-header).

## reference-allocator-awareness

**Question.** Is `bsl::optional<T&>` allocator-aware when `T` is?

**Status.** SETTLED: no.

**Decided by.** Steve Downey, 2026-12-17.

**Decision.** `bsl::optional<T&>` has no allocator and never becomes an owner.
It has no `allocator_type`, no `get_allocator`, and no allocator-extended constructor.
`UsesBslmaAllocator` is `false` for it, which the existing trait already gives.

**Why.**

- It constructs no `T`, so there is nothing for an allocator to supply.
  `bsl::optional<T>` keeps one even when empty because it may construct a `T` later.
- An allocator it did hold would be a second one, unrelated to the referent's, and `get_allocator()` would invite mistaking one for the other.
  `r->get_allocator()` asks the object that has it.
- A `bsl::vector<bsl::optional<T&>>` passes its allocator only to elements that use one, so it leaves these alone.
- It stays one pointer and trivially copyable, so it is passed as cheaply as the `const T *` it replaces.
- Nothing about container propagation applies.
  `optional<T>` is not a Container, but it is enough like one that taking part in the allocator model as a value type is useful.
  `optional<T&>` is a restricted pointer that is also a range and a value type, and it has no allocator to propagate.

**Rejected: holding a `T` when `T` uses an allocator.** This would make every `bsl::optional` allocator-coherent, silently, by changing a reference into an owner.
[`owning_reference.example.cpp`](owning_reference.example.cpp) runs one set of generic functions under both rules, with `bsl` types and nothing from this branch.

| Generic code | Refers | Owns if `T` uses an allocator |
| --- | --- | --- |
| `addTo` on a map of `int` or `std::string` | updated | updated |
| `addTo` on a map of `bsl::string` | updated | returns `true`; map unchanged |
| `select` elements, then assign to each | changed | unchanged; every copy correctly in the arena, no leak |
| `getOr`, returning `const T&` | the value | dangles |

It compiles under both, and neither GCC 16 nor Clang 23 warns about any of it with `-Wall -Wextra`.
Code that only reads sees the right values, and the third row is fully allocator-coherent and still wrong, so checks on allocators pass.
A test of the template with `int` or `std::string` passes too.

**Log.**

**2026-12-17.** Steve Downey: propagation does not apply to `optional<T&>`, and turning a reference type into an owner for the sake of coherence would likely introduce more silent bugs, by changing what code means in an allocator context.
The example was written in answer.

**2026-12-17.** Steve Downey ruled: settled as above.

**2026-12-22.** Steve Downey proposed: allocator awareness in the BDE model is a property of owning.
A type is allocator-aware on account of what it owns, since an allocator supplies the memory of owned objects and takes it back, and does nothing else.
This is a proposition and not yet a ruling.
If it is true, the decision above follows from it and no longer needs a ruling of its own.
`bsl::optional<T>` owns a `T`, so it can be allocator-aware, and is when `T` is.
`bsl::optional<T&>` owns nothing, so it should not be.
The proposition gives "should not" and not "cannot": a type that owns nothing can still store an allocator, and it would be the second, unrelated one described under Why.
It also makes this entry one question where it was two, because the only way to make `bsl::optional<T&>` allocator-aware is to make it an owner, which is the alternative rejected above.
The premise left to defend is that `bsl::optional<T&>` stays a reference, and the example is the evidence for that.

Consequences drawn from the proposition, none of them ruled on:

- Owning is necessary and not sufficient.
  `bsl::optional<int>` owns and has no allocator, and `bslma::ManagedPtr` owns and does not declare the trait.
- A type that refers to a memory resource and owns nothing is not allocator-aware.
  BDE already says so of the allocator itself: `UsesBslmaAllocator<bsl::allocator<T>>` is `false`.
- An allocator is an argument of the operations that make an owner or fill one, and of none that make a reference.
  That is the table in [allocator-under-each-operation](#allocator-under-each-operation), read by row.
- A type with both owned and referring alternatives would be allocator-aware for the owned ones only: an `expected<T&, E>` for its `E`.
- In [pmr-optional-relation](#pmr-optional-relation), the allocator parameter of a `basic_optional<T&, A>` has nothing to do.

## allocator-under-each-operation

**Question.** Which allocator does the result of each operation have?

**Status.** PROPOSED as a reading; it is what BDE does already, given the fix.

**Decided by.** Nobody yet.

| Operation | Constructing, no allocator given | Constructing with allocator `a` | Assigning |
| --- | --- | --- | --- |
| Copy from an owner | the default; the source's is dropped | `a` | the target keeps its own |
| Move from an owner | the source's, carried along | `a`; a copy if the source's is not equal | the target keeps its own; a copy if not equal |
| Make a reference | none involved | not available | rebinds; none involved |

How `bsl::optional<T&>` uses it:

- **Converting to an owner** is always a copy, from a reference in any value category.
  So the result never has the referent's allocator unless the caller passes it.
  This matters beyond tidiness: inheriting it would tie the copy to the referent's arena.
- **`value_or` makes a new `T`**, so it is the one member that takes an allocator: `value_or(bsl::allocator_arg, a, u)`, provided only when `T` uses one.
  The plain form behaves as the primary template's does, with a wrinkle to document: the result has the default allocator when the optional is engaged, and the fallback's own when an rvalue fallback of type `T` is used.
  Code that cares should use the allocator form.
- **`transform`** returning an object keeps BDE's rule, that the new optional adopts the allocator of what the callable returned.
  Returning an lvalue gives `bsl::optional<U&>`, with none.

## reference-type-shape

**Question.** Should `bsl::optional<T&>` derive from `std::optional<T&>`, as `bsl::optional<T>` does for a `T` that does not allocate?

**Status.** PROPOSED: no; a specialization holding a pointer, the same in every language mode.

**Decided by.** Nobody yet.

**Why.** The base exists only from C++26 and libstdc++ 16, so deriving means two implementations, with the older one the one most code would use.
A single specialization is available from C++17 and can be used at once.
It also does not inherit the standard type's behaviour where [reference-from-expiring](#reference-from-expiring) wants something else.

**Cost.** A function template taking `const std::optional<U>&` will not deduce from it.
There are conversions both ways with `std::optional<T&>`, so ordinary functions are unaffected.

**Not before C++17.** Earlier modes lack the pieces to refuse a temporary reliably, and a `const T&` handle that accepts one is worse than none.
There the primary template's assertion refuses `bsl::optional<T&>`.

## temporary-refusal-support

**Question.** Can the refusal of temporaries be made to work on the compilers in use?

**Status.** PROPOSED.

**Decided by.** Nobody yet.

The rules are the standard type's: four value categories of the source, each with a deleted twin.
Two things are particular to BDE.

- **The string types.** `bsl::optional<const bsl::string&>` from a `std::string`, even an lvalue, would bind to a converted temporary.
  It is refused, as is a literal.
  Expect this to be the most common error when a `const bsl::string *` parameter is migrated.
- **The compiler support.** The intrinsic `__reference_constructs_from_temporary` is in GCC 13 and Clang 18 and later, in any language mode, and is used where `__has_builtin` reports it.
  Without it, only an lvalue whose address converts to `T *` is accepted.
  That refuses some safe uses, `reference_wrapper` among them, and accepts nothing the intrinsic would refuse.
  MSVC takes this second path; whether it has the intrinsic was not checked.

## reference-from-expiring

**Question.** May `transform` or `and_then` on an expiring `bsl::optional<T>` return a reference?

**Status.** PROPOSED for `transform`: no.
OPEN for `and_then`.

**Decided by.** Nobody yet.

The standard type allows both, and the result can refer into an object about to be destroyed.
`bsl::optional::transform` has never accepted a reference result, so refusing on an rvalue breaks nothing, and it can be relaxed later where the reverse could not.
An lvalue owner is allowed, and gives `bsl::optional<U&>`.

`and_then` is harder.
`std::move(key).and_then(lookup)`, where `lookup` returns a reference into a table, is safe and natural, and the rule refuses it.
The branch refuses it, for consistency; the workaround is to name the optional.

## nullable-value-ref

**Question.** How does this relate to `bdlb::NullableValueRef`?

**Status.** PROPOSED: both stay; they are different things.

**Decided by.** Nobody yet.

`NullableValueRef<T>` refers to a nullable object.
Assigning through it changes that object, and can empty or fill it.
`bsl::optional<T&>` may refer to a `T`, and assigning it changes what it refers to.
One is a reference to "a `T` or nothing", and the other is "a reference to a `T`, or nothing".
The first converts to the second and there is no way back, so a conversion in that direction is the only one worth adding.
It is not on this branch.
Decoders, which must create values, need the first.

`bdlb::NullableValue<T&>` should not be supported: it inherits the interface of an owner that can be filled in place.

## hash-of-handle

**Question.** Should `hashAppend` accept a `bsl::optional<T&>`?

**Status.** PROPOSED: no, deleted.

**Decided by.** Nobody yet.

`==` compares referents, so a hash would have to be of the referent, and a key's hash would change when someone else modified it.
The generic `hashAppend` would otherwise accept it silently.

## pmr-optional-relation

**Question.** What would a `pmr::optional` be, and what would `pmr::optional<T&>` be?

**Status.** PROPOSED.

**Decided by.** Nobody yet.

**Decision.** `pmr::optional<T>` is an alias that supplies the allocator argument of some `basic_optional<T, Allocator>`.
`pmr::optional<T&>` behaves exactly as `std::optional<T&>` does, and stores no allocator.

**Why.** A name in `pmr::` usually, though not always, is a type from elsewhere in `std::` with a different default argument.
It would be a surprise for one to differ significantly from the `std::` type given a polymorphic allocator.
`std::optional` has no allocator parameter, so there is nothing for an alias to supply, and an unrelated type under the `pmr::` name would be that surprise.
[P2047R7](https://open-std.org/JTC1/SC22/WG21/docs/papers/2024/p2047r7.html) reached the same shape: a separate `std::basic_optional`, with `pmr::optional` as its alias.

P2047R7 requires `T` to be Cpp17Destructible, which a reference is not, so it has no reference case.
One would have to be added, and the danger is adding it as an owner: see [reference-allocator-awareness](#reference-allocator-awareness).

**Not a conditional alias.** An alias choosing between `std::optional<T>` and an allocator-aware type would give the same type for `T&`, which looks attractive.
P2047 tried that and dropped it, because `template <class T> void foo(basic_optional<T>)` no longer deduces `T`.
So `basic_optional<T&, A>` is a distinct type from `std::optional<T&>`, with the same behaviour and conversions both ways.

**Log.**

**2026-12-17.** Steve Downey: a `pmr::` type should not differ significantly from the `std::` type that takes an allocator parameter, given a polymorphic allocator.
An earlier draft that made `pmr::optional` a conditional alias was withdrawn.

## generated-cpp03-header

**Question.** Is `bslstl_optional_cpp03.h` in step with `bslstl_optional.h`?

**Status.** Yes at the tip of the branch, as of 2026-12-20.
OPEN for the fix taken alone.

**Decided by.** Nobody yet.

The header was regenerated once, from the source as it is after both commits, with `sim_cpp11_features.py` from `bde-tools` at `2867642`.
Apart from the generation date, every difference from the header it replaces answers a change to the source, except one line of the tool's own description, which now names the program `.py` where it said `.pl`.

The fix and the specialization are separate commits, and the generated header is a third.
So neither of the first two has a generated header that matches it, and if the fix goes upstream alone the header has to be regenerated from that commit.
The move in the fix is written as a macro with a C++03 form for the generated header's sake.

In C++03 nothing an existing program does is changed: the specialization is inside a C++17 condition, and `bsl::optional<T&>` did not compile there before.

## What was run

All with the branch's header, unless it says otherwise.

| Check | Result |
| --- | --- |
| The component's driver, cases 1 to 33, GCC 16.2 in C++17, C++20 and C++26 | all pass |
| The same, Clang 23 with libstdc++ 16, C++26 | all pass |
| Cases 31 to 33 under ASan and UBSan, GCC 16.2, C++17 and C++26 | pass |
| Case 32 against the unpatched header, GCC 16.2, C++26 | fails, 14 checks |
| Cases 32 and 33 with the bare move put back, GCC 16.2 | case 33 fails in C++17 and C++26; case 32 fails in C++26 |
| The driver, cases 1 to 33, GCC 16.2 in C++03, with the regenerated header | all pass; 32 and 33 have nothing to test there |
| The driver, compile only, GCC 16.2, C++11 and C++14 | compiles |
| `bsl::optional<int&>` in C++14 | refused by the assertion |
| `bdlb_nullablevalue` driver, compile only, GCC 16.2, C++17 and C++26 | compiles |
| A small use of `bsl::optional<T&>` with `-Wall -Wextra -Wpedantic`, GCC 16.2 and Clang 23, C++17 | no warning from this component |
| `owning_reference.example.cpp`, GCC 16.2 in C++17 and C++26, Clang 23 in C++26 | same output from all three; `getOr` is a heap-use-after-free under ASan |

In C++17 and later the driver was linked against `bsl` objects compiled from `1ff966dbc8`, three commits before the base of this branch.
In `bsl` those commits remove two macros from `bslmf` headers and change nothing else.
The C++03 objects were compiled from this branch.

Earlier, on a prototype of the same code kept outside this repository, the constraints were compiled with GCC 11 to 17 and Clang 17, 18, 20, 23 and 24, in the C++17 to C++26 modes each supports.
That has not been repeated on this branch.

## What is not done

- The first two commits do not each carry a matching `bslstl_optional_cpp03.h`: [generated-cpp03-header](#generated-cpp03-header).
- The members of `bsl::optional<T&>` are defined in the class, which is not BDE form.
- MSVC has not been tried at all.
- C++11 and C++14 were compiled and not run.
- `bdlat` support, and iteration over the optional as a range, are not provided.
- The conversion from `bdlb::NullableValueRef` in [nullable-value-ref](#nullable-value-ref) is not provided.
- The BDE CMake build was not used; the driver was compiled directly.
