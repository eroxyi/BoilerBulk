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
    std::cerr << "curl initialization failed\n";
    return "";
  }

  std::string responseBody;
  curl_easy_setopt(curl, CURLOPT_URL, url.c_str());
  curl_easy_setopt(curl, CURLOPT_FOLLOWLOCATION, 1L);
  curl_easy_setopt(curl, CURLOPT_WRITEFUNCTION, writeCallback);
  curl_easy_setopt(curl, CURLOPT_WRITEDATA, &responseBody);
  // purdue's api can be slow during morning menu refreshes; 10s prevents hanging cron jobs indefinitely
  curl_easy_setopt(curl, CURLOPT_TIMEOUT, 10L);
  // catch http errors like 404 or 500 right away so we don't try parsing html error pages as json
  curl_easy_setopt(curl, CURLOPT_FAILONERROR, 1L);

  CURLcode result = curl_easy_perform(curl);
  curl_easy_cleanup(curl);

  if (result != CURLE_OK) {
    std::cerr << "network request failed for " << url << ": "
              << curl_easy_strerror(result) << "\n";
    return "";
  }
  return responseBody;
}

// returning an empty json object on network or parse failure lets callers query keys safely without exceptions
static nlohmann::json getJson(const std::string &url) {
  std::string responseBody = httpGet(url);
  if (responseBody.empty())
    return nlohmann::json::object();

  nlohmann::json parsedJson =
      nlohmann::json::parse(responseBody, nullptr, false);
  if (parsedJson.is_discarded()) {
    std::cerr << "failed to parse json response from " << url << "\n";
    return nlohmann::json::object();
  }
  return parsedJson;
}

nlohmann::json retrieveData() { return getJson(kBaseUrl + "locations/"); }

nlohmann::json retrieveData(const std::string &diningCourt) {
  std::time_t now = std::time(nullptr);
  char dateBuffer[11];
  // the purdue menu api expects dates in yyyy-mm-dd format
  std::strftime(dateBuffer, sizeof(dateBuffer), "%Y-%m-%d",
                std::localtime(&now));

  return getJson(kBaseUrl + "locations/" + diningCourt + "/" + dateBuffer);
}

nlohmann::json retrieveNutrition(const std::string &itemId) {
  return getJson(kBaseUrl + "items/" + itemId);
}
