#pragma once

#include <lvgl.h>
#include <cstdint>

namespace disk_test {
class SpeedDial {
public:
    void create(lv_obj_t *parent, bool writing);
    void resize(int diameter);
    void set(double mbps, int range, const char *text);
    lv_obj_t *object() const noexcept
    {
        return face_;
    }

private:
    lv_obj_t *face_{}, *track_{}, *scale_{}, *needle_{}, *hub_{}, *legend_{}, *value_{};
    int range_         = 100;
    int value_rounded_ = 0;
};
}  // namespace disk_test
