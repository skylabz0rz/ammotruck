local carriage = machine.body("carriage")
local traverse = machine.part("traverse")
local barrel = machine.part("barrel")
local tube = machine.part("recoil_tube")

function render(dt)
    if not dtb_howitzer_pose then
        return
    end
    local origin = carriage:position()
    local yaw, pitch, recoil = dtb_howitzer_pose(origin.x, origin.y, origin.z)
    if yaw then
        traverse:turn(yaw)
        barrel:turn(pitch)
        tube:slide(vector.create(0, 0, recoil))
    end
end
