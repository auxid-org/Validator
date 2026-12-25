// Every member of Auxid's class templates, with elements that own something or nothing, and with an arena. library.py
// checks this as if it belonged to Auxid's tests. Elements that borrow, such as a StringView, are not in here yet.
#include <auxid/macros.hpp>
#include <auxid/validator.hpp>
#include <memory>
#include <span>
import auxid;

AU_PROFILE(strict);

using ArenaRef = au::memory::AllocatorRef<au::memory::ArenaAllocator>;

template class au::containers::BasicString<au::memory::HeapAllocator>;
template class au::containers::BasicString<ArenaRef>;
template class au::containers::CompactVecBase<int, au::u32, au::memory::HeapAllocator>;
template class au::containers::CompactVecBase<au::String, au::u16, au::memory::HeapAllocator>;
template class au::containers::CompactVecBase<int, au::u32, ArenaRef>;
template class au::containers::HashMap<int, int>;
template class au::containers::HashMap<au::String, au::String>;
template class au::containers::HashSet<au::String>;
template class au::containers::Option<int>;
template class au::containers::Option<au::String>;
template class au::ResultT<int, au::Error>;
template class au::ResultT<au::String, au::Error>;
template class au::ResultT<void, au::Error>;
template class au::Mutex<au::String>;
template class au::MutexGuard<au::String>;
template class au::Arc<int>;
template class au::Atomic<int>;
template class au::containers::SlotMap<int>;
template class au::containers::SlotMap<au::String, ArenaRef>;
template class au::containers::HashMap<int, au::String, au::containers::Hash<int>, au::containers::EqualTo<int>,
                                       ArenaRef>;
template class au::containers::HashSet<int, au::containers::Hash<int>, au::containers::EqualTo<int>, ArenaRef>;
template class au::memory::StdAllocatorAdapter<int>;
template class au::memory::AllocatorRef<au::memory::ArenaAllocator>;
template class au::Function<auto(int)->int>;
template class au::SendFunction<auto(int)->int>;
template class au::ThreadT<true>;
template class au::ThreadT<false>;
