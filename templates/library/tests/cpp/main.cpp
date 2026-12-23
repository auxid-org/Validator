import auxid;
import auxid.test;

using namespace au;

auto main() -> int
{
  auxid::MainThreadGuard guard;
  return test::TestRegistry::run_all();
}
