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

//
//  PlatformTools.mm
//  bg2e
//
//  Created by Fernando Serrano Carpena on 6/11/25.
//

#include <bg2e/base/PlatformTools.hpp>
#include <bg2e/app/MainLoop.hpp>

#include <TargetConditionals.h>
#import <Foundation/Foundation.h>
#if TARGET_OS_OSX
#import <AppKit/AppKit.h>
#endif

#include <iostream>
#include <stdexcept>
#include <system_error>

namespace bg2e::base {

std::filesystem::path PlatformTools::applicationPath()
{
    @autoreleasepool {
        NSString * bundlePath = [[NSBundle mainBundle] bundlePath];
        if (bundlePath == nil)
        {
            throw std::runtime_error("Unable to resolve the application bundle path");
        }
        auto path = std::filesystem::path([bundlePath fileSystemRepresentation]);
        if (!path.is_absolute())
        {
            throw std::runtime_error("The resolved application bundle path is not absolute");
        }
        return path.lexically_normal();
    }
}

std::filesystem::path PlatformTools::settingsPath()
{
    std::filesystem::path basePath;
    auto appId = app::MainLoop::current()->appId();
    
    @autoreleasepool {
        NSArray  * paths = NSSearchPathForDirectoriesInDomains(
            NSApplicationSupportDirectory,
            NSUserDomainMask,
            YES
        );
        
        NSString * base = [paths firstObject];
        NSString * full = [base stringByAppendingPathComponent:[NSString stringWithUTF8String:appId.c_str()]];
        basePath = std::filesystem::path([full UTF8String]);
    }
    
    try {
        std::filesystem::create_directories(basePath);
    }
    catch (std::runtime_error err)
    {
        std::cerr << "Unable to create settings directory at path \"" << basePath << "\"" << std::endl;
    }
    return basePath;
}

std::filesystem::path PlatformTools::homePath()
{
    std::filesystem::path basePath;

    @autoreleasepool {
        NSString * homeDir = NSHomeDirectory();
        basePath = std::filesystem::path([homeDir UTF8String]);
    }

    return basePath;
}

std::filesystem::path PlatformTools::documentsPath()
{
    @autoreleasepool
    {
        NSURL *documents = [[[NSFileManager defaultManager]
            URLsForDirectory:NSDocumentDirectory inDomains:NSUserDomainMask] firstObject];
        const char* path = [documents fileSystemRepresentation];
        return path && *path ? std::filesystem::path(path) : homePath();
    }
}

bool PlatformTools::isFileManagerAvailable() noexcept
{
    return TARGET_OS_OSX;
}

bool PlatformTools::revealInFileManager(const std::filesystem::path& path) noexcept
{
#if TARGET_OS_OSX
    try
    {
        namespace fs = std::filesystem;
        std::error_code error;
        if (path.empty())
        {
            return false;
        }
        const auto absolute = fs::absolute(path, error);
        if (error || !fs::is_regular_file(absolute, error) || error)
        {
            return false;
        }
        @autoreleasepool
        {
            @try
            {
                NSURL* url = [NSURL fileURLWithFileSystemRepresentation:absolute.c_str()
                    isDirectory:NO relativeToURL:nil];
                NSWorkspace* workspace = [NSWorkspace sharedWorkspace];
                if (!url || !workspace)
                {
                    return false;
                }
                [workspace activateFileViewerSelectingURLs:@[url]];
                return true;
            }
            @catch (NSException* exception)
            {
                (void)exception;
                return false;
            }
        }
    }
    catch (...)
    {
        return false;
    }
#else
    (void)path;
    return false;
#endif
}

}
