#include <drogon/drogon.h>

int main() {
    auto response = drogon::HttpResponse::newHttpResponse();
    response->setStatusCode(drogon::k200OK);
    return response->statusCode() == drogon::k200OK ? 0 : 1;
}
