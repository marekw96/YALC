#include "IndexPage.hpp"
#include "static/header.html.hpp"
#include "static/footer.html.hpp"
#include "WebHelpers.hpp"
#include "BuildInfo.hpp"

IndexPage::IndexPage(Application &app)
    :app(app)
{
}

Response IndexPage::handle(const Request &request)
{
    Response response;
    response.headers.push_back(Headers::ContentType::text_html);
    web::printHeader(response, app);

    response.write("Welcome to Yet Another Led Controller<br />");
    response.write("Github project page: <a href=\"https://github.com/marekw96/YALC/tree/YALC2\">YALC2</a><br />");
    response.write("<br />");
    response.write("Build info:<br />");
    response.write("Tag: ").write(BuildInfo::GIT_TAG).write("<br />");
    response.write("Commit: ").write(BuildInfo::GIT_COMMIT).write("<br />");
    response.write("Build time: ").write(BuildInfo::TIME).write("<br />");

    response.write(footer_html);
    return response;
}

RequestHandler IndexPage::getHandler()
{
    RequestHandler req;
    req.uri = "/";
    req.handlerObject = this;
    req.handler = reinterpret_cast<RequestHandlerFunc>(&IndexPage::handle);

    return req;
}
