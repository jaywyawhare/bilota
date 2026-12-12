#pragma once

#include <functional>

int serve(int port, bool loopbackOnly, const std::function<void()> &session);
