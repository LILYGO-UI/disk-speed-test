#include "app.hpp"
#include "app_identity.h"
#include "pages/disk_test/disk_test_view.hpp"

#include <memory>

namespace {
struct AppState {
    disk_test::ViewModel model;
    disk_test::View view{model};
};
std::unique_ptr<AppState> state;
void app_open(const cm0_app_context_t *context)
{
    state = std::make_unique<AppState>();
    state->view.create(context->root, LILYGO_UI_DISK_SPEED_TEST_APP_NAME);
}
void app_close()
{
    state.reset();
}
const cm0_app_descriptor_t descriptor{
    CM0_APP_API_VERSION, sizeof(cm0_app_descriptor_t), LILYGO_UI_DISK_SPEED_TEST_APP_ID, app_open, app_close,
};
}  // namespace
extern "C" const cm0_app_descriptor_t *cm0_app_get_descriptor()
{
    return &descriptor;
}
