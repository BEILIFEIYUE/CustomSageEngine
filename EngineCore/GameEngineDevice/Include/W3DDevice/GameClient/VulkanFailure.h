// ---------------------------------------------------------------------------
// VulkanFailure.h -- CustomSageEngine: the renderer could not start. Without this the game went on without a picture: a black window, the
// music playing, the buttons working where nobody could see them.
// ---------------------------------------------------------------------------

#pragma once

/// the process's exit code then (the launcher knows it: the player has been told already)
#define VULKAN_FAILURE_EXIT_CODE 0x564B0001u

/// writes why to the log (standard error), tells the player and ends the process; nothing when the renderer runs. A test's run
/// (quiet) shows no message. VK8_ALLOW_NO_DEVICE=1: the game goes on without a picture, as before
void ExitIfNoVulkan( void *window, bool quiet );
