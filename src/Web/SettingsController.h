#ifndef MIKROBASE_SETTINGSCONTROLLER_H
#define MIKROBASE_SETTINGSCONTROLLER_H

#include "ApiRouter.h"
#include "WebContext.h"

namespace mikrobase {

// System settings, main owner only.
//   GET /api/settings              {name: value, ...}
//   PUT /api/settings              {name: value, ...}   only known names; ports 1..65535
// Ports and the interim interval are read at start-up: the answer says restartRequired.
class SettingsController
{
public:
    explicit SettingsController(WebContext &context) : m_context(context) {}
    void Register(ApiRouter &router);

private:
    WebContext &m_context;
};

} // namespace mikrobase

#endif // MIKROBASE_SETTINGSCONTROLLER_H
