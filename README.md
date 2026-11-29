# BoilerBulk

> A personalized daily meal planner and macro optimizer for Purdue University dining courts.

## The Problem

Meeting daily nutritional targets—especially protein and calorie goals—is a constant challenge for college students balancing rigorous course schedules, workouts, and campus commutes. At Purdue University, five separate dining courts operate with menus that change daily, offering hundreds of food items with varying macro profiles. Manually scouring menus, looking up nutrition facts, calculating servings, and figuring out which dining court best meets your bulking, cutting, or maintenance goals takes significant time every day.

BoilerBulk solves this by automating menu retrieval, nutritional analysis, and meal planning into a single fast, local tool.

## How It Works

BoilerBulk processes daily dining information through an automated pipeline:

1. **Menu & Nutrition Retrieval**: BoilerBulk connects to Purdue's Menus API (`api.hfs.purdue.edu`) using `libcurl` to fetch open dining courts, daily meal offerings (Breakfast, Lunch, Dinner), and per-item nutrition facts (calories, protein).
2. **Profile & External Intake Accounting**: The user profile defines body weight, nutritional targets, and fitness goals (cut, maintain, bulk). If the user has already eaten off-campus items (e.g., protein shake or snack), BoilerBulk parses `external_food.json` and subtracts those nutrients from the daily target.
3. **Knapsack Optimization**: A bounded 0/1 knapsack dynamic programming algorithm evaluates combinations of foods for each meal, utilizing binary chunking and convolution across meals to maximize protein intake while respecting calorie ceilings.
4. **Plan Generation**: The optimal plan is displayed in the terminal and exported to `output/daily_plan.txt`, detailing the recommended dining court per meal, exact food items and servings, macro totals, and remaining flex calories.

![System Architecture](systemDesign.png)

## Technology Stack

| Technology | Category | Purpose |
|---|---|---|
| **C++17** | Core Language | Application logic, menu data structures, and DP knapsack optimization |
| **Bash** | Automation & Shell | Build workflows, profile generation, and daily execution scripts |
| **libcurl** | Networking Library | HTTP requests to Purdue's HFS Dining API |
| **nlohmann/json** | JSON Library | Parsing API responses, user profiles, and external food logs |
| **JSON** | Data Storage | Local storage for user profile, external foods, and cached menu data |
| **CMake (3.16+)** | Build System | Cross-platform build configuration and compilation |
| **cron** | Task Scheduler | Automated morning execution of the meal planner |
| **Linux** | OS Environment | Primary development and execution platform |

## Prerequisites

Before building BoilerBulk, ensure you have a C++17 compiler, CMake, Git, libcurl, and nlohmann-json installed.

On Ubuntu or Debian-based distributions:

```bash
sudo apt update
sudo apt install build-essential cmake git libcurl4-openssl-dev nlohmann-json3-dev
```

## Installation and Build

### 1. Clone the Repository

```bash
git clone https://github.com/eroxyi/BoilerBulk.git
cd BoilerBulk
```

### 2. Configure with CMake

```bash
cmake -S . -B build
```

### 3. Build the Executable

```bash
cmake --build build
```

The compiled binary will be placed at `build/BoilerBulk`.

## Usage & Setup

### 1. Configure Your Profile

Run the interactive profile setup script to configure your body weight, goal, and any off-campus foods eaten:

```bash
./scripts/setup_profile.sh
```

The script will prompt for your weight and goal (`bulk`, `cut`, or `maintain`), calculate target macros, and prompt for any external foods (e.g., protein shakes).

Configuration files are saved to `~/.config/dining-planner/` (or locally in `data/`):
- `data/profile.json`:
  ```json
  {
    "weight_kg": 75.0,
    "goal": "bulk",
    "calorie_target": 2800,
    "protein_target": 150.0
  }
  ```
- `data/external_food.json`:
  ```json
  {
    "foods": [
      {
        "name": "Protein Shake",
        "calories": 160,
        "protein_g": 30.0,
        "quantity": 1
      }
    ]
  }
  ```

### 2. Run BoilerBulk

Execute the compiled application directly:

```bash
./build/BoilerBulk
```

Or run via the daily runner script (which builds if necessary and logs execution):

```bash
./scripts/run_daily.sh
```

### 3. Example Terminal Output

When executed, BoilerBulk queries the daily menus, runs the optimizer, prints the daily plan, and outputs top protein-dense options:

```text
Fetching Earhart...
Fetching Ford...
Fetching Hillenbrand...
Fetching Wiley...
Fetching Windsor...

----- Plan: Wiley (bulk) -----

=== Logged External Foods ===
1x Protein Shake (30g protein, 160 cal)
External Total: 30g protein, 160 cal
Remaining Dining Targets: 120g protein, 2640 cal

=== Breakfast ===
(nothing)

=== Lunch [Wiley] ===
2x Beef Birria (44.8g protein, 432 cal)
1x Grated Parmesan Cheese (11.3g protein, 113 cal)

=== Dinner [Wiley] ===
4x Beef Pot Roast (87.6g protein, 820 cal)

Dining Total: 143.7g protein, 1365 cal
Daily Total (including external): 173.7g protein, 1525 cal
Daily Targets: 150g protein, 2800 cal

Remaining Flex Calories: 1275 cal
(use these for carbs, sides, or snacks as you like)

----- Top protein dense items -----

=== Lunch ===
1. Beef Birria [Wiley]: 0.41 (22.4g protein, 216 cal)
2. Grilled Chicken Breast [Ford, Windsor]: 0.38 (26.0g protein, 270 cal)
...
```

The finalized plan is automatically written to `output/daily_plan.txt`.

## Daily Automation (Cron)

To have BoilerBulk run automatically every morning at 7:00 AM, install the daily cronjob:

```bash
./scripts/setup_cron.sh
```

The cron job runs `scripts/run_daily.sh` in the background, updating `output/daily_plan.txt` and logging results to `output/cron.log`.

### Morning Phone Push Notifications (ntfy.sh)

BoilerBulk can automatically send your generated daily meal plan straight to your phone every morning using the free, open-source [ntfy.sh](https://ntfy.sh) push notification service. No account, API keys, or third-party registration are required:

1. Install the **ntfy** app on your phone (iOS or Android), or open a browser to `https://ntfy.sh/<your_topic>`.
2. Subscribe to any unique topic name (e.g. `boilerbulk_eroxyi`).
3. Set your topic during profile configuration (`./scripts/setup_profile.sh`), add `"ntfy_topic": "<your_topic>"` to `data/profile.json`, or set `export BOILERBULK_NTFY_TOPIC="<your_topic>"`.
4. When `scripts/run_daily.sh` runs every morning, it will automatically publish your meal plan as a high-priority push notification. You can also trigger it manually at any time:

```bash
./scripts/notify.sh output/daily_plan.txt <your_topic>
```

## Roadmap

- [x] Integrate Purdue Dining API using `libcurl` to retrieve live locations, daily menus, and item nutrition.
- [x] Parse JSON menu items and configurations using `nlohmann/json`.
- [x] Interactive setup script (`scripts/setup_profile.sh`) for user profile and target macro calculations.
- [x] External food logging (`data/external_food.json`) to adjust remaining daily nutritional needs.
- [x] Bounded knapsack DP optimization algorithm to select best items under calorie targets.
- [x] Multi-court planning allowing different dining courts across breakfast, lunch, and dinner.
- [x] Automated morning runner and cron setup (`scripts/run_daily.sh`, `scripts/setup_cron.sh`).
- [x] Push notification service to send `output/daily_plan.txt` directly to user's phone via messaging API (ntfy.sh).
- [ ] Schedule-aware dining court selection based on class locations and time gaps.
- [ ] Support selectable optimization modes (Balanced Convenience vs. Pure Protein Maximization).

## Demo

- **Video Walkthrough**: [BoilerBulk Walkthrough Demo](https://youtu.be/placeholder) *(Replace with unlisted YouTube link)*

## Privacy & License

- User profiles and schedules are stored locally on the user's system and are never sent to external servers.
- This project is licensed under the Apache License 2.0. See [LICENSE](LICENSE) for details.
