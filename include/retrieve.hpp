#pragma once
#include <nlohmann/json.hpp>
#include <string>

// queries purdue hfs api for available dining locations
nlohmann::json retrieveData();

// fetches today's meal stations and food item ids for a specific dining court
nlohmann::json retrieveData(const std::string &diningCourt);

// fetches detailed macronutrient values (protein, calories) for a given item id
nlohmann::json retrieveNutrition(const std::string &itemId);
