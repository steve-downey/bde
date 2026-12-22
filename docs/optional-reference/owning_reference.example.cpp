// owning_reference.example.cpp                                       -*-C++-*-
//
// Why 'optional<T&>' must not become an owner when 'T' uses an allocator.
//
// The tempting rule: in an allocator-aware library, 'optional<T&>' holds a
// 'T', so that it has an allocator and everything stays allocator-coherent.
//
// Below, the same generic code is instantiated under both rules.  It compiles
// under both.  It behaves the same under both for 'int' and 'std::string', and
// for 'bsl::string' wherever the result is only read.  The memory accounting
// is perfect.  It is still wrong.
//
// Needs only BDE and C++17.

#include <bslma_defaultallocatorguard.h>
#include <bslma_testallocator.h>
#include <bslma_usesbslmaallocator.h>
#include <bsl_iostream.h>
#include <bsl_map.h>
#include <bsl_optional.h>
#include <bsl_string.h>
#include <bsl_type_traits.h>
#include <bsl_vector.h>

#include <string>

using namespace BloombergLP;

// ----------------------------------------------------------------------------
//                              THE TWO RULES
// ----------------------------------------------------------------------------

/// The least of `optional<T&>` that the code below needs: a pointer.
template <class T>
class Handle {
    T *d_ptr_p = nullptr;

  public:
    Handle() = default;
    Handle(T& object) : d_ptr_p(&object) {}

    explicit operator bool() const { return d_ptr_p; }
    T& operator*() const { return *d_ptr_p; }
    T *operator->() const { return d_ptr_p; }
};

/// `optional<T&>` refers to a `T`, for every `T`.
struct Refers {
    template <class T>
    using OptionalRef = Handle<T>;
};

/// `optional<T&>` refers to a `T`, unless `T` uses an allocator, when it
/// holds one.
struct Coherent {
    template <class T>
    using OptionalRef = bsl::conditional_t<
                                bslma::UsesBslmaAllocator<T>::value,
                                bsl::optional<bsl::remove_cv_t<T> >,
                                Handle<T> >;
};

// ----------------------------------------------------------------------------
//                         ORDINARY GENERIC CODE
// ----------------------------------------------------------------------------

/// Return the value for the specified `key` in the specified `map`, if any.
template <class RULE, class MAP>
typename RULE::template OptionalRef<typename MAP::mapped_type>
lookup(MAP& map, const typename MAP::key_type& key)
{
    auto it = map.find(key);
    if (it == map.end()) {
        return {};                                                    // RETURN
    }
    return it->second;
}

/// Add the specified `more` to the value for `key`.  Return `false` if there
/// is none.
template <class RULE, class MAP, class MORE>
bool addTo(MAP& map, const typename MAP::key_type& key, const MORE& more)
{
    auto value = lookup<RULE>(map, key);
    if (!value) {
        return false;                                                 // RETURN
    }
    *value += more;
    return true;
}

/// Return the value for `key`, or the specified `fallback` if there is none.
template <class RULE, class MAP>
const typename MAP::mapped_type& getOr(
                                   MAP&                             map,
                                   const typename MAP::key_type&    key,
                                   const typename MAP::mapped_type& fallback)
{
    auto value = lookup<RULE>(map, key);
    if (!value) {
        return fallback;                                              // RETURN
    }
    return *value;
}

/// Return the elements of the specified `range` equal to the specified
/// `wanted`, in a vector using the specified `allocator`.
template <class RULE, class T>
auto select(bsl::vector<T>&         range,
            const T&                wanted,
            bsl::allocator<char>    allocator)
{
    bsl::vector<typename RULE::template OptionalRef<T> > result(allocator);
    for (T& element : range) {
        if (element == wanted) {
            result.emplace_back(element);
        }
    }
    return result;
}

// ----------------------------------------------------------------------------
//                                 THE USE
// ----------------------------------------------------------------------------

template <class RULE, class T, class MORE>
void update(const char *type, const T& start, const MORE& more)
{
    bsl::map<int, T> map;
    map.emplace(1, start);

    const bool found = addTo<RULE>(map, 1, more);

    bsl::cout << "  addTo<" << type << ">: returned "
              << (found ? "true" : "false") << ", map has '" << map.at(1)
              << "'\n";
}

template <class RULE>
void selectAndReplace()
{
    bslma::TestAllocator data("data");
    bslma::TestAllocator arena("arena");
    bslma::TestAllocator other("default");
    bslma::DefaultAllocatorGuard guard(&other);

    const bsl::string old("a name too long for the small buffer", &data);
    bsl::vector<bsl::string> names(3, old, &data);
    {
        auto selected = select<RULE>(names, old, &arena);
        for (auto& name : selected) {
            *name = "changed";
        }
        bsl::cout << "  select: " << selected.size() << " selected, default "
                  << "allocator used " << other.numBlocksTotal()
                  << " times\n";
    }
    bsl::cout << "          afterwards names[0] is '" << names[0]
              << "'; arena blocks leaked: " << arena.numBlocksInUse()
              << "\n";
}

template <class RULE>
void useAll(const char *rule)
{
    bsl::cout << rule << "\n";
    update<RULE>("int", 40, 2);
    update<RULE>("std::string", std::string("old"), "+new");
    update<RULE>("bsl::string", bsl::string("old"), "+new");
    selectAndReplace<RULE>();
}

int main(int argc, char **)
{
    useAll<Refers>("optional<T&> always refers");
    useAll<Coherent>("optional<T&> owns if T uses an allocator");

    if (argc > 1) {
        // The reference returned by 'getOr' is into a destroyed local.

        bsl::map<int, bsl::string> map;
        map.emplace(1, "a value too long for the small buffer");
        const bsl::string fallback("none");

        bsl::cout << "getOr, always refers: "
                  << getOr<Refers>(map, 1, fallback) << bsl::endl;
        bsl::cout << "getOr, owns: "
                  << getOr<Coherent>(map, 1, fallback) << bsl::endl;
    }
}
