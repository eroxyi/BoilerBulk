# BoilerBulk
## Overview

Finding meals that fit nutritional goals while balancing classes, workouts, and travel time can be challenging for college students. BoilerBulk aims to simplify this process by analyzing available dining court options and generating meal recommendations tailored to each user's needs.

The application retrieves daily menu information from Purdue's dining API, evaluates available food options against user-defined nutritional targets, and considers scheduling constraints to recommend meals throughout the day.

The project is designed to run locally on Linux, with a C++ core responsible for menu processing, nutritional calculations, and meal selection. Bash scripts handle execution and automation.

## Features

### Personalized Nutrition

- Configure daily calorie and protein targets.
- Specify a fitness goal, such as bulking, cutting, or maintaining weight.
- Account for food consumed outside dining courts, including protein shakes and protein bars.
- Calculate remaining daily nutritional targets before recommending meals.

### Dining Court API 

- Retrieve daily dining court menus through Purdue's dining API.
- Process available menu items and nutritional information.
- Support meal recommendations based on the food available that day.

### Schedule-Aware Planning

- Use a manually entered class schedule to identify potential meal windows.
- Consider dining court operating hours and estimated travel time.
- Recommend meals that fit the user's daily schedule.

### Optimization Modes

The planner is designed to support two meal selection strategies:

**Balanced Mode**

Balances protein intake with practical considerations, including travel time, schedule compatibility, and calorie targets.

**Protein Maximization Mode**

Prioritizes protein intake while respecting calorie limits, scheduling constraints, and dietary restrictions.

### Local Execution and Automation

- Run the planner locally from the command line.
- Store user settings and schedules in JSON configuration files.
- Generate a daily meal plan as a text file.
- Support future automated daily execution through Bash and `cron`.

## Technology Stack

| Technology | Purpose |
|---|---|
| C++17 | Core application and meal selection algorithms |
| Bash | Build, execution, and automation scripts |
| libcurl | HTTP requests to Purdue's dining API |
| nlohmann/json | JSON parsing and configuration management |
| CMake | Build configuration and project compilation |
| Git | Version control |
| cron | Planned daily execution |
| Linux | Primary development and execution environment |

## Prerequisites

Before building the application, install the following tools and libraries:

- A C++17-compatible compiler, such as GCC.
- CMake.
- Git.
- libcurl development libraries.
- The nlohmann/json library.
- Bash.

On Ubuntu or a similar Debian-based Linux distribution, the required packages can generally be installed with:

```bash
sudo apt update
sudo apt install build-essential cmake git libcurl4-openssl-dev nlohmann-json3-dev
```

Package availability may vary by Linux distribution.

## Installation

### 1. Clone the Repository

```bash
git clone git@github.com:eroxyi/BoilerBulk.git 
cd BoilerBulk 
```

### 2. Configure the Project

Generate the build files with CMake:

```bash
cmake -S . -B build
```

### 3. Build the Application

```bash
cmake --build build
```

### 4. Run the Application

```bash
./build/BoilerBulk
```

Or execute via the daily runner script:

```bash
./scripts/run_daily.sh
```

## Configuration

The application uses JSON files to separate user-specific settings from the program logic.

### User Profile

The user profile stores nutritional targets and meal planning preferences. BoilerBulk searches for the configuration at `~/.config/dining-planner/profile.json` or `data/profile.json`.

You can generate your profile automatically using the provided setup script:

```bash
# Interactive profile configuration:
./scripts/setup_profile.sh

# Non-interactive CLI configuration:
./scripts/setup_profile.sh --weight-kg 75 --goal bulk
./scripts/setup_profile.sh --weight-lbs 170 --goal cut --calories 2100 --protein 170
```

Profile format:

```json
{
  "weight_kg": 75,
  "goal": "bulk",
  "calorie_target": 2800,
  "protein_target": 150
}
```

These values are illustrative and should be adjusted to the user's needs.

### Class Schedule

The class schedule records class times and locations so the planner can identify potential meal windows.

Example:

```json
{
  "classes": [
    {
      "day": "Monday",
      "start": "09:30",
      "end": "10:20",
      "location": "WALC"
    },
    {
      "day": "Monday",
      "start": "13:30",
      "end": "14:20",
      "location": "POTR"
    }
  ]
}
```

### External Food Log

The external food log records nutritional intake from sources outside the dining courts. BoilerBulk searches for the configuration at `~/.config/dining-planner/external_food.json` or `data/external_food.json`.

You can log external foods interactively during setup when running:

```bash
./scripts/setup_profile.sh
```

You will be asked if you would like to log any external foods (e.g. protein shakes, Greek yogurt).

Example:

```json
{
  "foods": [
    {
      "name": "Protein Shake",
      "calories": 160,
      "protein_g": 30,
      "quantity": 1
    }
  ]
}
```

The planner can use these records to subtract consumed calories and protein from the user's daily targets.

## Output

The application is intended to generate a daily meal plan in:

```text
output/daily_plan.txt
```

The plan may include:

- Recommended dining court.
- Suggested meal time.
- Selected food items.
- Estimated calories and protein per meal.
- Daily nutritional totals.
- Remaining calorie and protein targets.

## Daily Automation (Cron)

To have BoilerBulk run automatically every morning, use the provided cron management script:

```bash
# Install cronjob to run at 7:00 AM every morning (default):
./scripts/setup_cron.sh

# Install with a custom morning time (e.g., 8:15 AM):
./scripts/setup_cron.sh --time 08:15

# Check if the cronjob is active:
./scripts/setup_cron.sh --status

# Remove the cronjob:
./scripts/setup_cron.sh --remove
```

The cronjob runs `scripts/run_daily.sh`, which:
- Automatically locates and builds the application if needed.
- Fetches the daily menus and generates `output/daily_plan.txt`.
- Logs timestamped execution status to `output/cron.log`.

Alternatively, you can manually add the entry to your user crontab (`crontab -e`):

```cron
0 7 * * * /bin/bash /path/to/BoilerBulk/scripts/run_daily.sh >/dev/null 2>&1
```

## Privacy

The application is designed to run locally and store configuration and output files on the user's computer.

User profiles and schedules may contain personal information. These files should not be committed to a shared Git repository. Example configuration files should contain only fictional or non-personal values.

## License

This project is licensed under the Apache License, Version 2.0. See the [LICENSE](LICENSE) file for the full license text.

Copyright 2026 Purdue Meal Planner contributors.
