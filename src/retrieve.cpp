#include "retrieve.hpp"
#include <ctime>
#include <curl/curl.h>
#include <iostream>

static const std::string kBaseUrl = "https://api.hfs.purdue.edu/menus/v2/";

static size_t writeCallback(void *data, size_t size, size_t count, void *out) {
  static_cast<std::string *>(out)->append(static_cast<char *>(data),
                                          size * count);
  return size * count;
}

static std::string httpGet(const std::string &url) {
  CURL *curl = curl_easy_init();
  if (!curl) {
    std::cerr << "curl init failed\n";
    return "";
  }

  std::string body;
  curl_easy_setopt(curl, CURLOPT_URL, url.c_str());
  curl_easy_setopt(curl, CURLOPT_FOLLOWLOCATION, 1L);
  curl_easy_setopt(curl, CURLOPT_WRITEFUNCTION, writeCallback);
  curl_easy_setopt(curl, CURLOPT_WRITEDATA, &body);
  curl_easy_setopt(curl, CURLOPT_TIMEOUT, 10L);

  CURLcode res = curl_easy_perform(curl);
  curl_easy_cleanup(curl);

  if (res != CURLE_OK) {
    std::cerr << "curl error for " << url << ": " << curl_easy_strerror(res)
              << "\n";
    return "";
  }
  return body;
}

// a failed request gives an empty object; bad JSON gives a "discarded" value.
static nlohmann::json getJson(const std::string &url) {
  std::string body = httpGet(url);
  if (body.empty())
    return nlohmann::json::object();
  return nlohmann::json::parse(body, nullptr, false);
}

nlohmann::json retrieveData() { return getJson(kBaseUrl + "locations/"); }

nlohmann::json retrieveData(const std::string &diningCourt) {
  std::time_t now = std::time(nullptr);
  char date[11];
  std::strftime(date, sizeof(date), "%Y-%m-%d", std::localtime(&now));

  return getJson(kBaseUrl + "locations/" + diningCourt + "/" + date);
}

nlohmann::json retrieveNutrition(const std::string &itemID) {
  return getJson(kBaseUrl + "items/" + itemID);
}
