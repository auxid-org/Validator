import @NAME@;

using namespace au;

auto main() -> int
{
  auxid::MainThreadGuard guard;
  Logger &log = auxid::get_thread_logger();
  log.info("Hello from {}!", "@NAME@");
  return 0;
}
