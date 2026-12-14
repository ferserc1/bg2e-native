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

#include "AppDelegate.hpp"

#include <bg2e/app/MessageBox.hpp>
#include <bg2e/draw/FrameContext.hpp>

namespace bg2e_composer {

bool AppDelegate::startSimulation()
{
    if (_simulation || _volume || lightmapBakeActive())
    {
        _status = "Finish editing or baking before starting simulation";
        return false;
    }
    try
    {
        // Called after interaction cancellation and history settlement in prepareFrame.
        _simulation = std::make_unique<SimulationSession>(scene());
        _overlay->setEnabled(false);
        setScene(_simulation->preview);
        DefaultRenderLoopDelegate::prepareFrame();
        if (auto* controller = _stage->orbitCamera())
        {
            controller->cancelInput();
        }
        ++_workspaceInputEpoch;
        _transformKeys.clear();
        _spaceNavigation = false;
        synchronizeSceneTransformGizmo();
        _status = "Simulation running";
        return true;
    }
    catch (const std::exception& error)
    {
        if (_simulation)
        {
            // The UI has not switched yet. Preserve the originating workspace.
            restoreSimulationDocument();
        }
        _status = std::string("Cannot start simulation: ") + error.what();
        bg2e::app::MessageBox::showError("Simulation", _status);
        return false;
    }
}

void AppDelegate::update(const bg2e::draw::FrameContext& frame)
{
    if (!_simulation)
    {
        DefaultRenderLoopDelegate::update(frame);
        return;
    }
    try
    {
        _simulation->advance(frame.sceneDeltaSeconds);
        DefaultRenderLoopDelegate::update(frame);
    }
    catch (const std::exception& error)
    {
        // Scene attachment and resource retirement must wait until pre-acquisition.
        _simulationError = error.what();
        requestSceneFrame();
    }
}

void AppDelegate::stopSimulation()
{
    if (!_simulation)
    {
        return;
    }
    restoreSimulationDocument();
    ++_workspaceInputEpoch;
    synchronizeSceneTransformGizmo();
    if (_simulationStopped)
    {
        _simulationStopped();
    }
    _status = "Simulation stopped";
    if (!_simulationError.empty())
    {
        _status += ": " + _simulationError;
        _simulationError.clear();
        bg2e::app::MessageBox::showError("Simulation", _status);
    }
    requestSceneFrame();
}

void AppDelegate::restoreSimulationDocument()
{
    // Scene attachment clears the overlay's edge meshes. Rebuild them during
    // preparation, before the first editor frame can request a line mesh.
    _overlay->setEnabled(true);
    setScene(_simulation->authored);
    DefaultRenderLoopDelegate::prepareFrame();
    // The renderer has drained outstanding work and detached the preview.
    releaseSimulation();
}

void AppDelegate::releaseSimulation()
{
    if (_simulation)
    {
        auto preview = _simulation->preview;
        _previewAction = {};
        _previewMessage.clear();
        _simulation.reset();
        _stage->discardCandidate(preview);
    }
}

}
