#include "Debug.h"
#include <stdio.h>

bool vkSucceeded(VkResult result, const char *operation)
{
    if (result != VK_SUCCESS) {
        fprintf(stderr, "%s failed (VkResult %d)\n", operation, result);
        return false;
    }
    return true;
}
