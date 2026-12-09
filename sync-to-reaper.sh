#!/bin/bash

# This script syncs the latest version of the project to the Reaper user files directory. If we are running on 
# a mac then this directory is ~/Library/Application Support/Reaper. On windows it is %APPDATA%\REAPER.

# Create a variable to hold the path to the Reaper user files directory
reaper_user_files_dir=""
# Check the operating system and set the path accordingly
if [[ "$OSTYPE" == "darwin"* ]]; then
    reaper_user_files_dir="$HOME/Library/Application Support/Reaper"
elif [[ "$OSTYPE" == "msys" ]]; then
    reaper_user_files_dir="$APPDATA/REAPER"
else
    echo "Unsupported operating system: $OSTYPE"
    exit 1
fi

# Create a variable to hold the path to the project directory
project_dir="$(pwd)"
# Create variables for the effects and scripts directories
effects_dir="$project_dir/Effects"
scripts_dir="$project_dir/Scripts"

# Sync the subdirecectories of the Effects and Scripts directories to the same paths in the Reaper Scripts
# and Effects directories.

rsync -av "$effects_dir/" "$reaper_user_files_dir/Effects/"
rsync -av "$scripts_dir/" "$reaper_user_files_dir/Scripts/"

# Print a message indicating that the sync is complete
echo "Sync complete. The latest version of the project has been synced to the Reaper user files directory."
