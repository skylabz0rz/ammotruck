function step(dt)
    if dtb_truck_open_terminal and machine.occupied() and machine.pressed("terminal") then
        dtb_truck_open_terminal()
    end
end
