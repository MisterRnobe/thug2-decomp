#pragma once

namespace net {
class Transport;
}

namespace net::macos {
Transport& transport();
// Address operations for the in-process transport, with external name resolution disabled.
Transport& local_names();
}
