#include "bootstrap/providers.h"

#include "app/Providers/AppServiceProvider.h"
#include "app/Providers/RouteServiceProvider.h"
#include "Mochi/Bridge/ServiceProvider.h"

namespace Bootstrap {

std::vector<std::unique_ptr<Illuminate::Support::ServiceProvider>> makeProviders(Illuminate::Application& app) {
    std::vector<std::unique_ptr<Illuminate::Support::ServiceProvider>> providers;
    providers.push_back(std::make_unique<App::Providers::AppServiceProvider>(app));
    providers.push_back(std::make_unique<App::Providers::RouteServiceProvider>(app));
    providers.push_back(std::make_unique<Mochi::Bridge::ServiceProvider>(app));
    return providers;
}

}
