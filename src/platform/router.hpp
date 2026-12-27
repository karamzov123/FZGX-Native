// The host's router: by itself it lets nobody in from outside. Most open a port when a program at home asks,
// in one of two ways: NAT-PMP, or UPnP.
#pragma once
#include <string>

namespace router {
enum State { OFF, ASKING, OPEN, SHARED, NO_ANSWER };    // SHARED: the provider gives several homes one address, so nobody gets in
void open(int port);            // starts to ask, beside everything else
void close();                   // and takes it back; it does not wait long
State state();
std::string address();          // OPEN: for the friends, with the port if it is not the usual one
} // namespace router
