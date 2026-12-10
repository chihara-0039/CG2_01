#include "Logger.h"
#include <iostream>

namespace Engine {
namespace Logger {
void Log(const std::string &message) {
    std::cout << message;
}
}

} // namespace Engine
