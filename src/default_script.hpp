#pragma once
static const char* DEFAULT_MAIN_LUA = R"LUA(
VERSION = "main.lua v1"
local W, H = api.W, api.H
local GW, GH = 384, 448
local sqrt, sin, cos, abs, max, min = math.sqrt, math.sin, math.cos, math.abs, math.max, math.min

-- ===== AYARLAR: hissi buradan ayarla, kaydedince aninda yenilenir =====
local CFG = {
  use_joy = true,
  joy_radius = 55,
  joy_dead = 0.18,
  joy_curve = true,
  speed = 4.0,
  focus_speed = 2.0,
  drag_gain = 1.0,
  drag_focus = 0.4,
}

local mode = "menu"
local touches = {}
local TH6_ANM = nil
local scanLines, scroll = {}, 0
local P, bullets, frame = {x = 0, y = 0, inv = 0, hits = 0}, {}, 0
local dragx, dragy, bombreq = 0, 0, false

local BOMB  = {x = 310, y = 580, r = 44}
local FOCUS = {x = 310, y = 670, r = 38}
local EXIT  = {x = 296, y = 454, w = 82, h = 30}
local BACK  = {x = 112, y = H - 70, w = 160, h = 50}
local MENU = {}
for i = 1, 4 do MENU[i] = {x = 52, y = 172 + (i - 1) * 72, w = 280, h = 56} end

    local function inrect(r, x, y) return x >= r.x and x <= r.x + r.w and y >= r.y and y <= r.y + r.h end
    local function incirc(c, x, y) local dx, dy = x - c.x, y - c.y; return dx * dx + dy * dy <= c.r * c.r end
    local function center(s, y, sc, r, g, b)
    api.text((W - api.textw(s, sc)) / 2, y, s, sc, r or 255, g or 255, b or 255)
    end
    local function button(r, label, cr, cg, cb)
    api.rect(r.x, r.y, r.w, r.h, cr, cg, cb)
    api.text(r.x + (r.w - api.textw(label, 2)) / 2, r.y + r.h / 2 - 7, label, 2, 255, 255, 255)
    end

    -- ===== ARSIV TARAMA =====
    local function scan()
    scanLines = {}
    local function add(s, kind) scanLines[#scanLines + 1] = {s, kind}; api.log(s) end
    add("Klasor: " .. api.docs)
    local dat, pb = 0, 0
    local archiveFiles={}
    for _, f in ipairs(api.find(".dat")) do archiveFiles[#archiveFiles+1]=f end
    for _, f in ipairs(api.find(".tha")) do archiveFiles[#archiveFiles+1]=f end
    for _, f in ipairs(archiveFiles) do
            dat = dat + 1
            local h, ents = api.pbg3_open(f.path)
            if not h then
                add("[-] " .. f.name .. " : PBG3 degil", "bad")
                else
                    pb = pb + 1
                    local ok, chk, anm = 0, 0, 0
                    local anmInfo = {}
                    for i, e in ipairs(ents) do
                        local d = api.pbg3_get(h, i)
                        if d then
                            ok = ok + 1
                            if api.pbg3_verify(h, i) then chk = chk + 1 end
                                if e.name:lower():sub(-4) == ".anm" and anm < 2 and #d >= 64 then
                                    anm = anm + 1
                                    local t = {pcall(string.unpack, "<I4I4I4I4I4I4I4I4I4I4I4I4I4I4I4I4", d)}
                                    if t[1] then
                                        anmInfo[#anmInfo + 1] = "  ANM " .. e.name .. " " .. #d .. "b"
                                        anmInfo[#anmInfo + 1] = "   spr:" .. t[2] .. " scr:" .. t[3] .. " " .. t[5] .. "x" .. t[6] .. " fmt:" .. t[7]
                                        anmInfo[#anmInfo + 1] = "   nameoff:" .. t[9] .. " thtx:" .. t[14] .. " next:" .. t[16]
                                        end
                                        end
                                        end
                                        end
                                        add("[+] " .. f.name, "ok")
                                        add("    format: " .. (api.pbg_format(h) or "unknown"), "info")
                                        add("    dosya:" .. #ents .. " cikarilan:" .. ok .. " chk:" .. chk, "info")
                                        for i = 1, min(5, #ents) do add("    " .. ents[i].name .. " " .. ents[i].size, "info") end
                                            for _, s in ipairs(anmInfo) do add(s, "info") end
                                                end
                                                end
                                                add("")
                                                add(".dat: " .. dat .. "  PBG3: " .. pb, "info")
                                                end

                                                local function load_th6()
                                                scanLines = {}
                                                local archives = {}
                                                for _, f in ipairs(api.find(".dat")) do archives[#archives+1] = f end
                                                for _, f in ipairs(api.find(".tha")) do archives[#archives+1] = f end
                                                local function add(s, kind) scanLines[#scanLines + 1] = {s, kind}; api.log(s) end
                                                add("Touhou 6 kaynaklarini yukluyor...", "info")
                                                local files, extracted = 0, 0
                                                for _, f in ipairs(archives) do
                                                    local h, ents = api.pbg3_open(f.path)
                                                    if h then
                                                        files = files + #ents
                                                        for i = 1, #ents do
                                                            if api.pbg3_extract(h, i) then extracted = extracted + 1 end
                                                        end
                                                        add("[+] " .. f.name .. " (" .. #ents .. " dosya)", "ok")
                                                    else
                                                        add("[-] " .. f.name .. " PBG3 arsivi degil", "bad")
                                                    end
                                                end
                                                local anms, sprites = 0, 0
                                                for _, f in ipairs(api.find(".anm")) do
                                                    local d = api.read(f.path)
                                                    if d then
                                                        local ah, aents = api.anm_open(d)
                                                        if ah then
                                                            anms = anms + 1
                                                            for i = 1, #aents do
                                                                sprites = sprites + aents[i].sprites
                                                                if not TH6_ANM and aents[i].width > 0 and aents[i].sprites > 0 then
                                                                    TH6_ANM = {handle = ah, entry = i, sprite = 1}
                                                                end
                                                            end
                                                            for i = 1, #aents do api.anm_extract(ah, i) end
                                                        end
                                                    end
                                                end
                                                add("ANM: " .. anms .. " dosya, " .. sprites .. " sprite", "ok")
                                                add("Hazir: " .. extracted .. "/" .. files .. " dosya")
                                                add("Cikis: " .. api.docs .. "/_th6_extracted", "info")
                                                scroll = 0
                                                mode = "scan"
                                                end

                                                -- ===== DEMO =====
                                                local function demo_reset()
                                                P = {x = GW / 2, y = GH - 50, inv = 90, hits = 0, focus = false}
                                                bullets, frame, dragx, dragy, bombreq = {}, 0, 0, 0, false
                                                end

                                                local function demo_update()
                                                frame = frame + 1
                                                local focus, jx, jy = false, 0, 0
                                                if api.key_down("Left") then jx = jx - 1 end
                                                if api.key_down("Right") then jx = jx + 1 end
                                                if api.key_down("Up") then jy = jy - 1 end
                                                if api.key_down("Down") then jy = jy + 1 end
                                                if api.key_down("Left Shift") or api.key_down("Right Shift") then focus = true end
                                                if api.key_down("Z") then bombreq = true end
                                                for _, t in pairs(touches) do
                                                    if t.role == "focus" then focus = true end
                                                        if t.role == "joy" then
                                                            local dx, dy = t.x - t.cx, t.y - t.cy
                                                            local len = sqrt(dx * dx + dy * dy)
                                                            if len > CFG.joy_radius then
                                                                local k = (len - CFG.joy_radius) / len
                                                                t.cx, t.cy = t.cx + dx * k, t.cy + dy * k
                                                                dx, dy = t.x - t.cx, t.y - t.cy
                                                                len = CFG.joy_radius
                                                                end
                                                                local m = len / CFG.joy_radius
                                                                if m >= CFG.joy_dead then
                                                                    m = (m - CFG.joy_dead) / (1 - CFG.joy_dead)
                                                                    if CFG.joy_curve then m = m * (2 - m) end
                                                                        jx, jy = dx / len * m, dy / len * m
                                                                        end
                                                                        t.jx, t.jy = jx, jy
                                                                        end
                                                                        end
                                                                        P.focus = focus
                                                                        if CFG.use_joy then
                                                                            local sp = focus and CFG.focus_speed or CFG.speed
                                                                            P.x, P.y = P.x + jx * sp, P.y + jy * sp
                                                                            else
                                                                                local s = (focus and CFG.drag_focus or 1) * CFG.drag_gain
                                                                                P.x, P.y = P.x + dragx * s, P.y + dragy * s
                                                                                end
                                                                                dragx, dragy = 0, 0
                                                                                P.x = max(8, min(GW - 8, P.x)); P.y = max(12, min(GH - 12, P.y))

                                                                                if bombreq then bullets = {}; P.inv = max(P.inv, 90); bombreq = false end
                                                                                    if frame % 4 == 0 then
                                                                                        for k = 0, 2 do
                                                                                            local a = frame * 0.11 + k * 2.094
                                                                                            bullets[#bullets + 1] = {x = GW / 2, y = 100, vx = cos(a) * 2.2, vy = sin(a) * 2.2}
                                                                                            end
                                                                                            end
                                                                                            if P.inv > 0 then P.inv = P.inv - 1 end
                                                                                                local alive = {}
                                                                                                for i = 1, #bullets do
                                                                                                    local b = bullets[i]
                                                                                                    b.x, b.y = b.x + b.vx, b.y + b.vy
                                                                                                    if b.x > -20 and b.x < GW + 20 and b.y > -20 and b.y < GH + 20 then
                                                                                                        alive[#alive + 1] = b
                                                                                                        if P.inv == 0 then
                                                                                                            local dx, dy = b.x - P.x, b.y - P.y
                                                                                                            if dx * dx + dy * dy < 42 then P.hits = P.hits + 1; P.inv = 120 end
                                                                                                                end
                                                                                                                end
                                                                                                                end
                                                                                                                bullets = alive
                                                                                                                end

                                                                                                                local function demo_draw()
                                                                                                                api.clip(0, 0, GW, GH)
                                                                                                                api.rect(0, 0, GW, GH, 10, 20, 45)
                                                                                                                for i = 0, 29 do
                                                                                                                    api.rect((i * 97) % GW, (i * 53 + frame * (1 + i % 3)) % GH, 2, 2, 80, 90, 140)
                                                                                                                    end
                                                                                                                    for _, b in ipairs(bullets) do
                                                                                                                        api.circle(b.x, b.y, 5, 255, 60, 80, 255, 8)
                                                                                                                        api.circle(b.x, b.y, 3, 255, 230, 230, 255, 8)
                                                                                                                        end
                                                                                                                        local blink = P.inv > 0 and (frame // 4) % 2 == 0
                                                                                                                        if TH6_ANM and not blink then
                                                                                                                            api.anm_draw(TH6_ANM.handle, TH6_ANM.entry, TH6_ANM.sprite, P.x, P.y, 1.0)
                                                                                                                        else
                                                                                                                            api.rect(P.x - 8, P.y - 12, 16, 24, 255, 255, 255, blink and 90 or 255)
                                                                                                                        end
                                                                                                                        if P.focus then api.circle(P.x, P.y, 3, 255, 40, 40, 255, 8) end
                                                                                                                            api.clip()
                                                                                                                            api.rect(0, GH, W, H - GH, 20, 20, 35)
                                                                                                                            api.text(8, 456, "KONTROL: " .. (CFG.use_joy and "JOYSTICK" or "SURUKLE"), 1.5, 255, 255, 255)
                                                                                                                            api.text(8, 476, "VURULMA: " .. P.hits .. "  MERMI: " .. #bullets, 1.5, 255, 180, 200)
                                                                                                                            api.rect(EXIT.x, EXIT.y, EXIT.w, EXIT.h, 90, 40, 40)
                                                                                                                            api.text(EXIT.x + 18, EXIT.y + 8, "EXIT", 1.5, 255, 255, 255)
                                                                                                                            api.circle(BOMB.x, BOMB.y, BOMB.r, 200, 140, 40, 150, 24)
                                                                                                                            api.circle(FOCUS.x, FOCUS.y, FOCUS.r, 50, 100, 180, P.focus and 220 or 130, 24)
                                                                                                                            api.text(BOMB.x - 22, BOMB.y - 6, "BOMB", 1.5)
                                                                                                                            api.text(FOCUS.x - 25, FOCUS.y - 6, "FOCUS", 1.5)
                                                                                                                            local joyShown = false
                                                                                                                            for _, t in pairs(touches) do
                                                                                                                                if t.role == "joy" then
                                                                                                                                    joyShown = true
                                                                                                                                    api.circle(t.cx, t.cy, CFG.joy_radius, 255, 255, 255, 40, 28)
                                                                                                                                    api.circle(t.cx + (t.jx or 0) * CFG.joy_radius, t.cy + (t.jy or 0) * CFG.joy_radius, 24, 255, 255, 255, 140, 20)
                                                                                                                                    end
                                                                                                                                    end
                                                                                                                                    if CFG.use_joy and not joyShown then api.circle(110, 600, CFG.joy_radius, 255, 255, 255, 25, 28) end
                                                                                                                                        if not CFG.use_joy then api.text(20, 590, "Parmagini surukle", 1.5, 120, 120, 150) end
                                                                                                                                            end

                                                                                                                                            -- ===== CALLBACK'LER =====
                                                                                                                                            function touch(kind, id, x, y)
                                                                                                                                            if mode == "menu" then
                                                                                                                                                if kind == "down" then
                                                                                                                                                    if inrect(MENU[1], x, y) then demo_reset(); touches = {}; mode = "demo"
                                                                                                                                                        elseif inrect(MENU[2], x, y) then CFG.use_joy = not CFG.use_joy
                                                                                                                                                            elseif inrect(MENU[3], x, y) then scan(); scroll = 0; touches = {}; mode = "scan"
                                                                                                                                                            elseif inrect(MENU[4], x, y) then load_th6(); touches = {} end
                                                                                                                                                                end
                                                                                                                                                                elseif mode == "scan" then
                                                                                                                                                                    if kind == "down" then touches[id] = {role = "ui", y = y, moved = 0}
                                                                                                                                                                    elseif kind == "move" then
                                                                                                                                                                        local t = touches[id]
                                                                                                                                                                        if t then scroll = scroll - (y - t.y); t.moved = t.moved + abs(y - t.y); t.y = y end
                                                                                                                                                                            else
                                                                                                                                                                                local t = touches[id]
                                                                                                                                                                                if t and t.moved < 12 and inrect(BACK, x, y) then mode = "menu" end
                                                                                                                                                                                    touches[id] = nil
                                                                                                                                                                                    end
                                                                                                                                                                                    else -- demo
                                                                                                                                                                                        if kind == "down" then
                                                                                                                                                                                            if inrect(EXIT, x, y) then mode = "menu"; touches = {}
                                                                                                                                                                                            elseif incirc(BOMB, x, y) then touches[id] = {role = "bomb"}; bombreq = true
                                                                                                                                                                                                elseif incirc(FOCUS, x, y) then touches[id] = {role = "focus"}
                                                                                                                                                                                                elseif CFG.use_joy then
                                                                                                                                                                                                    if x < 230 then touches[id] = {role = "joy", x = x, y = y, cx = x, cy = y} end
                                                                                                                                                                                                        else touches[id] = {role = "drag", x = x, y = y} end
                                                                                                                                                                                                            elseif kind == "move" then
                                                                                                                                                                                                                local t = touches[id]
                                                                                                                                                                                                                if t then
                                                                                                                                                                                                                    if t.role == "drag" then dragx = dragx + (x - t.x); dragy = dragy + (y - t.y) end
                                                                                                                                                                                                                        if t.x then t.x, t.y = x, y end
                                                                                                                                                                                                                            end
                                                                                                                                                                                                                            else touches[id] = nil end
                                                                                                                                                                                                                                end
                                                                                                                                                                                                                                end

                                                                                                                                                                                                                                function update()
                                                                                                                                                                                                                                if mode == "demo" then demo_update() end
                                                                                                                                                                                                                                    end

                                                                                                                                                                                                                                    function draw()
                                                                                                                                                                                                                                    api.rect(0, 0, W, H, 12, 12, 22)
                                                                                                                                                                                                                                    if mode == "menu" then
                                                                                                                                                                                                                                        center("TouhouPort", 70, 4, 255, 200, 220)
                                                                                                                                                                                                                                        center(VERSION, 130, 1.5, 160, 160, 190)
                                                                                                                                                                                                                                        button(MENU[1], "DEMO BASLAT", 170, 50, 90)
                                                                                                                                                                                                                                        button(MENU[2], "KONTROL: " .. (CFG.use_joy and "JOYSTICK" or "SURUKLE"), 40, 70, 130)
                                                                                                                                                                                                                                        button(MENU[3], "ARSIVLERI TARA", 40, 70, 130)
                                                                                                                                                                                                                                        button(MENU[4], "TH6-19 KAYNAKLARINI YUKLE", 72, 50, 110)
                                                                                                                                                                                                                                        center("scripts/main.lua degisirse otomatik yenilenir", 440, 1.2, 130, 130, 160)
                                                                                                                                                                                                                                        elseif mode == "scan" then
                                                                                                                                                                                                                                            local maxs = max(0, #scanLines * 18 - (H - 100))
                                                                                                                                                                                                                                            scroll = max(0, min(maxs, scroll))
                                                                                                                                                                                                                                            for i, l in ipairs(scanLines) do
                                                                                                                                                                                                                                                local y = 10 + (i - 1) * 18 - scroll
                                                                                                                                                                                                                                                if y > -18 and y < H - 80 then
                                                                                                                                                                                                                                                    local k = l[2]
                                                                                                                                                                                                                                                    if k == "ok" then api.text(8, y, l[1], 1.5, 100, 255, 100)
                                                                                                                                                                                                                                                        elseif k == "bad" then api.text(8, y, l[1], 1.5, 255, 90, 90)
                                                                                                                                                                                                                                                            else api.text(8, y, l[1], 1.5, 220, 220, 220) end
                                                                                                                                                                                                                                                                end
                                                                                                                                                                                                                                                                end
                                                                                                                                                                                                                                                                button(BACK, "GERI", 40, 90, 160)
                                                                                                                                                                                                                                                                else
                                                                                                                                                                                                                                                                demo_draw()
                                                                                                                                                                                                                                                                end
                                                                                                                                                                                                                                                                end
                                                                                                                                                                                                                                                                )LUA";
