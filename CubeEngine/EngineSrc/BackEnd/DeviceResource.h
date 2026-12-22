#pragma once

namespace tzw
{
class DeviceResource
{
public:
    virtual ~DeviceResource() = default;
};

// Transfer ownership. The last submitted frame may still reference the device object.
void g_RetireDeviceResource(DeviceResource* resource);
}
