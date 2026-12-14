#pragma once

// Answers the routes in setupPortal::REFUSED_ROUTES with 404 on the portal's
// web server. Given to wm.setWebServerCallback: WiFiManager calls it for every
// new portal, before it registers its own routes.
void registerSetupPortalRoutes();
