local left = machine.ram("left_leg_ram")
local right = machine.ram("right_leg_ram")

local function move(ram, joint, deploy)
    local minimum, maximum = machine.joint_range(joint)
    local target = if deploy then maximum else minimum
    local error = target - machine.joint(joint)
    ram:ask(if math.abs(error) <= 0.15 then 0 else math.clamp(error / 5, -1, 1))
end

function step(dt)
    local deploy = machine.lever("stabilizers") > 0.5
    move(left, "fold_left", deploy)
    move(right, "fold_right", deploy)
end
