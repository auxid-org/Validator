import Kinds
/-!
The validator's model of the standard library: data only, no program.

After a change, `python3 tests/validator/tables.py <auxid-validator> --write` writes `library.txt`, which is built into
the validator. A row that lets the validator accept more needs a test in `tests/validator/rows.cpp`, or a reason there.
-/
namespace AuxidRules

/-- Classes. A name in a namespace of its own has that in front, as in `filesystem::path`. -/
def classes : List Group := [
    { are := .modelled
      names := ["basic_string", "basic_string_view", "span", "vector", "optional", "unique_ptr", "shared_ptr",
        "pair", "initializer_list", "map", "multimap", "unordered_map", "unordered_multimap", "set", "multiset",
        "unordered_set", "unordered_multiset", "nullopt_t", "default_delete", "allocator", "source_location",
        "strong_ordering", "weak_ordering", "partial_ordering"] },
    { are := .table
      names := ["map", "multimap", "unordered_map", "unordered_multimap", "set", "multiset", "unordered_set",
        "unordered_multiset"] },
    { are := .view
      names := ["basic_string_view", "span"] },
    { are := .ownsStream
      names := ["basic_ostringstream", "basic_istringstream", "basic_stringstream", "basic_ofstream",
        "basic_ifstream", "basic_fstream"] },
    { are := .stream
      names := ["basic_ostream", "basic_istream", "basic_iostream"] },
    { are := .defaultPolicy
      names := ["allocator", "char_traits", "default_delete", "less", "hash", "equal_to"] },
    -- Also names such as normal_distribution, in_place_t and those of iterators: that is code. The last two tell a
    -- constructor to call another one.
    { are := .hiddenRules
      names := ["mutex", "timed_mutex", "recursive_mutex", "recursive_timed_mutex", "shared_mutex",
        "shared_timed_mutex", "condition_variable", "condition_variable_any", "latch", "barrier",
        "counting_semaphore", "once_flag", "thread", "jthread", "bitset", "coroutine_handle", "stop_token",
        "stop_source", "stop_callback", "piecewise_construct_t", "allocator_arg_t"] },
    { are := .selfContained
      names := ["filesystem::path", "filesystem::directory_entry", "error_code", "__thread_id", "error_condition",
        "_Container_proxy"] }, -- Microsoft's, which only the allocators of containers get to see.
    -- A container inside another one has to be the library's own: that is code.
    { are := .onlyElements
      names := ["variant", "deque", "queue", "stack"] },
    { are := .elementsInside
      names := ["vector", "optional", "unique_ptr", "array", "pair", "tuple"] },
    -- Moving from the others leaves nothing in them.
    { are := .keepsPromise
      names := ["optional", "pair", "tuple", "array"] },
    { are := .emptyAfterMove
      names := ["vector", "unique_ptr", "shared_ptr", "basic_string"] },
    -- An array is another matter, since some of its functions do not check.
    { are := .checksElements
      names := ["deque", "queue", "stack"] },
    { are := .walkedByFor
      names := ["vector", "basic_string", "basic_string_view", "span", "array", "deque"] },
    -- And the maps and sets.
    { are := .walkedByViews
      names := ["vector", "basic_string", "array", "deque"] },
    -- libc++, libstdc++, and then Microsoft's.
    { are := .walkingPointer
      names := ["__wrap_iter", "__normal_iterator", "_Vector_iterator", "_Vector_const_iterator",
        "_String_iterator", "_String_const_iterator", "_String_view_iterator", "_Span_iterator", "_Array_iterator",
        "_Array_const_iterator"] },
    -- libc++, libstdc++, and then Microsoft's.
    { are := .indexPosition
      names := ["__wrap_iter", "__normal_iterator", "_Vector_iterator", "_Vector_const_iterator", "_String_iterator",
        "_String_const_iterator"] },
    -- libc++, libstdc++, and then Microsoft's, whose tables of hashes are lists. The unchecked ones are the base
    -- classes of the others, and have some of their functions.
    { are := .nodePosition
      names := ["__map_iterator", "__map_const_iterator", "__tree_iterator", "__tree_const_iterator",
        "__hash_map_iterator", "__hash_map_const_iterator", "__hash_iterator", "__hash_const_iterator",
        "_Rb_tree_iterator", "_Rb_tree_const_iterator", "__detail::_Node_iterator",
        "__detail::_Node_const_iterator", "__detail::_Node_iterator_base", "_Tree_iterator",
        "_Tree_const_iterator", "_Tree_unchecked_const_iterator", "_List_iterator", "_List_const_iterator",
        "_List_unchecked_const_iterator"] },
    -- Those that hold something hand it to one thread at a time.
    { are := .forThreads
      names := ["mutex", "timed_mutex", "recursive_mutex", "recursive_timed_mutex", "shared_mutex",
        "shared_timed_mutex", "condition_variable", "condition_variable_any", "latch", "barrier",
        "counting_semaphore", "once_flag", "thread", "jthread", "stop_token", "stop_source", "atomic_flag"] },
    -- These have nothing but what their arguments show, or own what they point to. So do the modelled ones.
    { are := .sendsElements
      names := ["map", "multimap", "set", "multiset", "unordered_map", "unordered_multimap", "unordered_set",
        "unordered_multiset", "deque", "list", "forward_list", "queue", "stack", "priority_queue", "variant"] }
  ]

/-- Objects and functions. -/
def functions : List Group := [
    { are := .standardOutput
      names := ["cout", "cerr", "clog", "wcout", "wcerr", "wclog"] },
    -- Also for float and long double, as in sqrtf and sqrtl.
    { are := .maths
      names := ["abs", "labs", "llabs", "fabs", "sqrt", "cbrt", "sin", "cos", "tan", "asin", "acos", "atan",
        "atan2", "sinh", "cosh", "tanh", "asinh", "acosh", "atanh", "exp", "exp2", "expm1", "log", "log2", "log10",
        "log1p", "pow", "hypot", "floor", "ceil", "trunc", "round", "rint", "fmod", "remainder", "fmin", "fmax",
        "fdim", "fma", "copysign", "erf", "erfc", "tgamma", "ldexp", "nextafter", "nearbyint"] },
    { are := .harmlessBuiltin
      names := ["__builtin_expect", "__builtin_expect_with_probability", "__builtin_is_constant_evaluated",
        "__builtin_trap", "__builtin_debugtrap", "__builtin_popcount", "__builtin_popcountll",
        "__builtin_popcountg", "__builtin_bswap16", "__builtin_bswap32", "__builtin_bswap64",
        "__builtin_add_overflow", "__builtin_sub_overflow", "__builtin_mul_overflow", "__builtin_FILE",
        "__builtin_LINE", "__builtin_FUNCTION", "__builtin_COLUMN", "__builtin_isnan", "__builtin_isinf",
        "__builtin_isfinite", "__builtin_signbit", "abort"] },
    { are := .comparison
      names := ["operator==", "operator!=", "operator<", "operator>", "operator<=", "operator>=", "operator<=>"] },
    { are := .printing
      names := ["format", "formatted_size", "print", "println"] },
    { are := .needsElement
      names := ["operator[]", "front", "back", "pop_back", "remove_prefix", "remove_suffix", "subspan", "first",
        "last"] },
    { are := .needsValue
      names := ["operator*", "operator->"] },
    -- Also all that start with emplace, destroy, uninitialized_ or start_lifetime, or end with _for_overwrite: that is
    -- code.
    { are := .hiddenRule
      names := ["unreachable", "assume_aligned", "bit_ceil", "gcd", "lcm", "saturate_div", "div_sat", "div", "ldiv",
        "lldiv", "imaxdiv", "launder", "apply", "invoke", "invoke_r", "visit", "get_if", "lock", "try_lock",
        "call_once", "is_sorted", "accumulate", "advance", "construct_at", "set_terminate", "set_new_handler",
        "setlocale", "global", "release", "swap_ranges", "sync_with_stdio"] },
    { are := .uncheckedElement
      names := ["operator[]", "front", "back", "pop_front", "pop_back", "operator*", "operator->"] },
    { are := .looksUp
      names := ["operator[]", "front", "back", "top"] },
    { are := .convertsNothing
      names := ["holds_alternative", "get", "swap", "size", "empty", "to_string", "operator()", "operator[]"] },
    { are := .writesStream
      names := ["flush", "put"] },
    { are := .readsStream
      names := ["get", "peek", "ignore", "unget", "putback", "gcount"] },
    { are := .streamState
      names := ["good", "bad", "eof", "fail", "operator bool", "operator!", "clear", "setstate"] },
    { are := .ownStreamOnly
      names := ["str", "is_open", "close", "open"] },
    { are := .manipulator
      names := ["endl", "flush", "ends", "ws"] },
    { are := .overView
      names := ["all_of", "any_of", "none_of", "count_if", "count", "contains", "binary_search"] }
  ]

/-- Member functions of the modelled classes. -/
def members : List Members := [
    { of := "basic_string"
      names := ["size", "length", "empty", "capacity", "clear", "reserve", "push_back", "pop_back", "append",
        "assign", "resize", "starts_with", "ends_with", "find", "compare", "substr"] },
    { of := "basic_string", gives := .self, looks := true
      names := ["operator[]", "at", "front", "back", "c_str", "data", "operator basic_string_view"] },
    { of := "basic_string", gives := .self
      names := ["operator+="] },
    { of := "basic_string_view"
      names := ["size", "length", "empty", "starts_with", "ends_with", "find", "compare", "remove_prefix",
        "remove_suffix"] },
    { of := "basic_string_view", gives := .contents, looks := true
      names := ["substr", "operator[]", "at", "front", "back", "data"] },
    { of := "span"
      names := ["size", "empty"] },
    { of := "span", gives := .contents, looks := true
      names := ["subspan", "first", "last", "operator[]", "front", "back", "data"] },
    { of := "vector"
      names := ["size", "empty", "capacity", "clear", "reserve", "pop_back"] },
    { of := "vector", stores := true
      names := ["push_back", "resize", "assign"] },
    { of := "vector", gives := .self, stores := true
      names := ["emplace_back"] },
    { of := "vector", gives := .self, looks := true
      names := ["operator[]", "at", "front", "back", "data"] },
    { of := "optional"
      names := ["has_value", "operator bool", "reset"] },
    { of := "optional", gives := .self, looks := true
      names := ["value", "operator*", "operator->"] },
    { of := "optional", gives := .contents
      names := ["value_or"] },
    { of := "source_location"
      names := ["line", "column", "file_name", "function_name"] },
    { of := "unique_ptr"
      names := ["operator bool", "reset"] },
    { of := "unique_ptr", gives := .self, looks := true
      names := ["operator*", "operator->"] },
    { of := "shared_ptr"
      names := ["operator bool", "reset", "use_count"] },
    { of := "shared_ptr", gives := .self, looks := true
      names := ["operator*", "operator->"] },
    -- All maps and sets. Looking up `m[key]` may add it, so that changes the map.
    { of := "table"
      names := ["size", "empty", "clear", "contains", "count", "erase", "reserve"] },
    { of := "table", gives := .self, looks := true
      names := ["at"] },
    { of := "table", stores := true
      names := ["insert", "emplace", "try_emplace", "insert_or_assign"] },
    { of := "table", gives := .self, stores := true
      names := ["operator[]"] }
  ]

/-- Algorithms that go from an iterator of a container to its end, or through a whole container. -/
def algorithms : List Algorithms := [
    { takes := .value
      names := ["find", "count", "contains", "lower_bound", "upper_bound", "binary_search"] },
    { takes := .nothing
      names := ["min_element", "max_element", "adjacent_find", "distance"] },
    { takes := .callable
      names := ["find_if", "find_if_not", "count_if", "all_of", "any_of", "none_of"] },
    { takes := .nothing, writes := true, sorts := true
      names := ["sort", "stable_sort"] },
    { takes := .nothing, writes := true
      names := ["reverse"] },
    { takes := .nothing, writes := true, empties := true
      names := ["unique"] },
    { takes := .value, writes := true
      names := ["fill"] },
    { takes := .value, writes := true, empties := true
      names := ["remove"] },
    { takes := .callable, writes := true, empties := true
      names := ["remove_if"] }
  ]

end AuxidRules
