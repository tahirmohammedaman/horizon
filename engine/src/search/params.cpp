#include "horizon/params.h"

#include <algorithm>

namespace horizon::params {

std::vector<Tunable>& registry() {
    static std::vector<Tunable> instance;
    return instance;
}

bool set(const std::string& name, int value) {
    for (Tunable& t : registry())
        if (t.name == name) {
            *t.value = std::clamp(value, t.min, t.max);
            return true;
        }

    return false;
}

#ifdef HORIZON_TUNE
Registrar::Registrar(const char* name, int* value, int min, int max) {
    registry().push_back({name, value, min, max});
}
#endif

}  // namespace horizon::params
