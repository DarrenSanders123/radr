// Kept apart from wm.cpp: the device headers wm.cpp needs include
// esp_http_server.h, which redefines HTTP_ANY with a value the Arduino web
// server does not know.
#include "setupPortalRoutes.h"

#include "WiFiManager.h"
#include "services/setupPortalPolicy.h"
#include "services/wm.h"

namespace {

void refuseSetupRoute() {
    wm.server->sendHeader("Connection", "close");
    wm.server->send(404, "text/plain", "Not available");
}

}  // namespace

// The web server answers a request with the first handler that matches it,
// upload callbacks included, so these win over WiFiManager's routes.
void registerSetupPortalRoutes() {
    for (const char *route : setupPortal::REFUSED_ROUTES) {
        wm.server->on(route, HTTP_ANY, refuseSetupRoute, []() {});
    }
}
