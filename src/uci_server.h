#pragma once

#include <functional>

int serveUci(int port, const std::function<void()> &session);
