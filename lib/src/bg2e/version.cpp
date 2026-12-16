/*
 *    business grade graphic engine (bg2 engine)
 *    Copyright (C) 2026  Fernando Serrano Carpena
 *
 *    This program is free software: you can redistribute it and/or modify
 *    it under the terms of the GNU General Public License as published by
 *    the Free Software Foundation, either version 3 of the License, or
 *    (at your option) any later version.
 *
 *    This program is distributed in the hope that it will be useful,
 *    but WITHOUT ANY WARRANTY; without even the implied warranty of
 *    MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
 *    GNU General Public License for more details.
 *
 *    You should have received a copy of the GNU General Public License
 *    along with this program.  If not, see <https://www.gnu.org/licenses/>.
 */

#include <bg2e/version.hpp>

#include <bg2e/VersionConfig.hpp>
#include <GitCommit.hpp>

namespace bg2e {

Version getEngineVersion() noexcept
{
    return {
        BG2E_ENGINE_VERSION_MAJOR,
        BG2E_ENGINE_VERSION_MINOR,
        BG2E_ENGINE_VERSION_PATCH
    };
}

Version getSDKVersion() noexcept
{
    return {
        BG2E_SDK_VERSION_MAJOR,
        BG2E_SDK_VERSION_MINOR,
        BG2E_SDK_VERSION_PATCH
    };
}

Version getPluginAPIVersion() noexcept
{
    return {
        BG2E_PLUGINS_VERSION_MAJOR,
        BG2E_PLUGINS_VERSION_MINOR,
        BG2E_PLUGINS_VERSION_PATCH
    };
}

const char* getVersionCommit() noexcept
{
    return BG2E_GIT_COMMIT;
}

const char* getBuildType() noexcept
{
    return BG2E_BUILD_TYPE;
}

}
