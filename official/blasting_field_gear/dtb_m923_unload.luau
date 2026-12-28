local driverDoor = machine.part("cargo_door_l")
local passengerDoor = machine.part("cargo_door_r")
local tailgate = machine.part("cargo_tailgate")
local chassis = machine.body("chassis")
local opening = 0
local reach = 0
local cable = 0.30

local function slider(id)
    return {machine.part(id .. "_a"), machine.part(id .. "_b"), machine.part(id .. "_c")}
end

local boom = slider("hoist_boom")
local inner = slider("hoist_inner")
local hook = slider("hoist_hook")
local augerBoom = slider("auger_boom")
local augerInner = slider("auger_inner")
local augerFold = machine.part("auger_fold")
local augerSpin = machine.part("auger_spin")
local guides = {}
for i = 1, 4 do
    guides[i] = slider("auger_guide_" .. i)
end
local drillReach, drillFold, drillFeed, drillSpin = 0, 0, 0, 0
local ropes = {}
for i = 0, 36 do
    ropes[i + 1] = slider("hoist_rope_" .. i)
end

local function move(parts, distance, span)
    local degrees = math.deg(math.asin(math.clamp(distance / (span or 6), -1, 1)))
    parts[1]:turn(degrees)
    parts[2]:turn(-2 * degrees)
    parts[3]:turn(degrees)
end

function render(dt)
    if not dtb_truck_door_opening then
        return
    end
    local p = chassis:position()
    local newOpening, newReach, newCable, newDrillReach, newFold, newFeed, newSpin = dtb_truck_door_opening(p.x, p.z)
    if newOpening then
        opening, reach, cable = newOpening, newReach, newCable
    end
    if newDrillReach then
        drillReach, drillFold, drillFeed, drillSpin = newDrillReach, newFold, newFeed, newSpin
    end
    driverDoor:turn(-108 * opening)
    passengerDoor:turn(108 * opening)
    tailgate:turn(-90 * opening)
    move(boom, reach * 0.54)
    move(inner, reach * 0.46)
    move(hook, -cable, 12)
    for i, rope in ropes do
        move(rope, -(cable - 0.30) * (i - 1) / (#ropes - 1), 12)
    end
    move(augerBoom, drillReach * 0.5)
    move(augerInner, drillReach * 0.5)
    augerFold:turn(-270 * drillFold)
    for _, guide in guides do
        move(guide, -drillFeed / 4)
    end
    augerSpin:turn(drillSpin % 360)
end
