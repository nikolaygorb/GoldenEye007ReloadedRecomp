// game_settings.cpp - GoldenEye's own settings owner (scope "ge").
#include "game_settings.h"

GameSettings::GameSettings() : rex::SettingOwner("ge")
{
}

GameSettings& GetGameSettings()
{
  static GameSettings settings;
  return settings;
}
