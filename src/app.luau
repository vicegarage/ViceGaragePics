-- The ViceGarage app on the game's phone (family.h). Every mod of the ViceGarage family carries this file and writes it into VISE's
-- scripts folder with two lines on top: MOD, its own name, and ICON, the app's picture. All copies run; they agree which one shows
-- the app (the newest BUILD, then the first name), and every mod sends that one its section over the event bus (family_wire.h).
-- The app's tile opens one of the game's own purple pages, drawn by VISE's UI kit (scripts\lib, part of VISE's install): a tab for
-- each mod, its rows as sliders, choices, actions and lines, the focused row's note on the right. Pad and keyboard both work.
local BUILD = 6  -- this script's own: raise it with every change, so the newest copy shows the app
local V = 1      -- the protocol's (family_wire.h)
local SELF = "vicegarage_app_" .. string.lower(MOD)
local g = vise.gameui
local ev = vise.events

local function say(s: string) vise.log("ViceGarage app (" .. MOD .. "): " .. s) end

local hasKit, UI = pcall(require, "ui_kit")
if not hasKit then UI = nil end

local here = false    -- our own plugin answered: without it this copy stays silent
local peers = {}      -- the other copies: script -> {v, build}
local owner = false   -- this copy shows the app
local sections = {}   -- mod -> its section, as the plugins sent it
local app: number? = nil
local picture: string? = nil
local wait = 0.0      -- seconds until the next try at the tile
local toldIcon = false

local page: any = nil       -- the kit's page while it is built
local pageMods: { string } = {}
local notice: string? = nil -- the game's own page saying the kit is missing
local asking = false        -- the game's Yes/No alert is up in the page's place
-- The phone stays open under the page and reads the game's menu controls too: while the page is open they are switched off, so the
-- phone's focus stays on our tile. The kit reads the keyboard and XInput pads itself, and Select and Back from the game's menu
-- family (0x43DBF61F, 0x308588E6), which stay on: Back closes the page and the phone with it.
local PHONE_KEYS = {
    0x911CB09E, 0x0DC15ADD, 0x6319DB71, 0x4403F97F, 0xB1DA5574, 0x05CA7C52,  -- up, down
    0xAD7FCC5B, 0x1AF81D9E, 0xA65EBAB4, 0x65F9EC5B, 0x82A9B758, 0xDEB34313,  -- left, right
    0x37933367, 0xC7B5340A, 0x22A3B800, 0x156F7119,                          -- select, back: script pad and frontend
    0xFBD7B3E6, 0xA4DB0458, 0x6DB8C62F, 0xD596CFB0, 0x771D6E13, 0x7C0162C0,  -- the phone's other buttons
}

local function hello(kind: string, answer: boolean?)
    ev.emit("vicegarage.app." .. kind, { v = V, build = BUILD, script = SELF, mod = MOD, answer = answer == true })
end

local function list()
    local out = {}
    for _, s in pairs(sections) do table.insert(out, s) end
    table.sort(out, function(a, b)
        if a.order ~= b.order then return (tonumber(a.order) or 0) < (tonumber(b.order) or 0) end
        return tostring(a.mod) < tostring(b.mod)
    end)
    return out
end

-- ---- text ----
local function clean(s: any): string
    local t = string.gsub(tostring(s or ""), "%c", " ")
    return t
end
-- "$7,500" as "$7.5k": the slider leaves room for five characters. The note on the right has the whole price.
local function short(v: string): string
    if not string.match(v, "^%$[%d,]+$") then return v end
    local n = tonumber((string.gsub(v, "[$,]", ""))) or 0
    local function one(x: number, unit: string): string
        local t = string.format("%.1f", x)
        t = string.gsub(t, "%.0$", "")
        return "$" .. t .. unit
    end
    if n >= 1000000 then return one(n / 1000000, "M") end
    if n >= 1000 then return one(n / 1000, "k") end
    return v
end
local function split(s: string): { string }
    local out = {}
    for part in string.gmatch(s, "[^|]+") do table.insert(out, part) end
    return out
end
local function tabName(mod: string): string
    local n = string.gsub(mod, "^ViceGarage", "")
    if n == "" then return "Garage" end
    if n == "Pics" then return "Pictures" end
    return n
end

-- ---- the page ----
local function press(mod: string, row: number, key: string)
    ev.emit("vicegarage.app.press", { v = V, mod = mod, row = row - 1, key = key })
end

-- Select on a row: the game's Yes/No alert first when the row asks. The page closes meanwhile: the kit draws every screen it has open,
-- and the page alone takes nearly all of the 400 sprites the game draws for scripts in a frame (each letter is one).
local function act(mod: string, i: number, r: any)
    local ask = clean(r.ask)
    if ask == "" then return press(mod, i, "enter") end
    local what = clean(r.select)
    local tab, list = page.tab, page:list()
    local at = list and list.selected or 1
    asking = true
    UI.close_all()
    UI.confirm(string.upper(string.sub(what, 1, 1)) .. string.sub(what, 2), ask, function(yes: boolean)
        local now = sections[mod] and sections[mod].rows[i]
        if yes and now and clean(now.select) ~= "" then press(mod, i, "enter") end  -- the row may have lost its action meanwhile
        asking = false
        if not page then return end
        page:open()
        page.tab = math.min(tab, #page.tabs)
        local back = page:list()
        if back then back:select(at) end
    end)
end

local function rowsOf(s: any): { any }
    local out = {}
    for i, r in ipairs(s.rows) do
        local label, state, value, note = clean(r.label), clean(r.state), clean(r.value), clean(r.note)
        local selects = clean(r.select) ~= ""
        local body = note
        local top = {}
        if state ~= "" then table.insert(top, state) end
        if r.change and r.slider and value ~= "" then table.insert(top, value) end  -- the slider shows it short
        if #top > 0 then body = table.concat(top, "  ·  ") .. (body ~= "" and "\n\n" .. body or "") end
        if selects then body ..= "\n\nSelect to " .. clean(r.select) .. "." end
        local spec: any = { id = i, label = label, detail = { title = label, body = body } }
        if r.change and r.slider then
            local place = math.clamp(math.floor(tonumber(r.place) or 0), 0, 10)
            spec.kind, spec.min, spec.max, spec.step, spec.value = "slider", 0, 10, 1, place
            spec.format = string.gsub(short(value), "%%", "%%%%")
            spec.was = place
            spec.on_change = function(v: number, _: any, row: any)
                press(s.mod, i, v > row.was and "right" or "left")
                row.was = v
            end
        elseif r.change then
            local options = split(clean(r.options))
            local at = table.find(options, value)
            if not at then options, at = { value }, 1 end
            spec.kind, spec.options, spec.index, spec.was = "choice", options, at, at
            spec.on_change = function(_: string, now: number, _: any, row: any)
                local n = #row.options
                press(s.mod, i, (n <= 1 or (now - row.was) % n == 1) and "right" or "left")
                row.was = now
            end
        elseif selects then
            spec.kind = "action"
            if value ~= "" or state ~= "" then spec.badge = value ~= "" and value or state end
        else
            spec.kind, spec.text = "info", value ~= "" and value or state
        end
        if selects and not (r.change and not r.slider) then  -- a choice's Select is its next value
            spec.on_select = function() act(s.mod, i, r) end
        end
        table.insert(out, spec)
    end
    return out
end

local function close()
    local was = page ~= nil and (asking or UI.is_open(page))
    page, pageMods = nil, {}  -- first: the alert's answer, given as it closes, then opens nothing
    if was then UI.close_all() end
    asking = false
end

-- The page anew when the mods in it changed, else only the rows (a row keeps the focus).
local function build()
    local all = list()
    local mods = {}
    for _, s in ipairs(all) do table.insert(mods, s.mod) end
    if page and table.concat(mods, "|") == table.concat(pageMods, "|") then
        for i, s in ipairs(all) do page.tabs[i].list:set_rows(rowsOf(s)) end
        return
    end
    local wasOpen = page ~= nil and UI.is_open(page)
    local at = page and page.tab or 1
    if wasOpen then UI.close_all() end
    local tabs = {}
    for _, s in ipairs(all) do table.insert(tabs, { name = tabName(tostring(s.mod)), rows = rowsOf(s) }) end
    if #tabs == 0 then tabs = { { name = "ViceGarage", rows = { { kind = "info", label = "Nothing to set up yet." } } } } end
    page, pageMods = UI.page({ title = "ViceGarage", tabs = tabs }), mods
    if wasOpen then
        page:open()
        page:set_tab(math.min(at, #tabs))
    end
end

local function refresh()
    if page and UI.is_open(page) then build() end
end

local function open()
    if not UI then
        if notice then return end
        local h, why = g.page("ViceGarage", "The ViceGarage app needs VISE's UI kit: the scripts\\lib folder of VISE 0.9.1 or newer. Install VISE again with its own installer.", { "Back" }, 0, 6)
        if type(h) == "string" then notice = h else say("no page: " .. tostring(why)) end
        return
    end
    page = nil
    build()
    page:open()
end

-- ---- who shows the app ----
local function better(av: number, ab: number, an: string, bv: number, bb: number, bn: string): boolean
    if av ~= bv then return av > bv end
    if ab ~= bb then return ab > bb end
    return an < bn
end
local function elect()
    local mine = here
    if mine then
        for name, p in pairs(peers) do
            if better(p.v, p.build, name, V, BUILD, SELF) then mine = false break end
        end
    end
    if mine == owner then return end
    owner = mine
    close()
    if app then g.phone.app_remove(app) app = nil end
    sections = {}
    if owner then
        say(UI and "shows the app" or "shows the app; VISE's UI kit (scripts\\lib) is missing")
        wait = 0
        ev.emit("vicegarage.app.ask", { v = V })
    end
end

ev.on("vicegarage.app.here", function(p: any)
    if type(p) ~= "table" or p.mod ~= MOD or here then return end
    here = true
    hello("hello")
    elect()
end)
ev.on("vicegarage.app.gone", function(p: any)
    if type(p) ~= "table" then return end
    if p.mod == MOD and here then
        here = false
        hello("bye")
        elect()
    end
    if sections[p.mod] then
        sections[p.mod] = nil
        refresh()
    end
end)
ev.on("vicegarage.app.hello", function(p: any)
    if type(p) ~= "table" or type(p.script) ~= "string" or p.script == SELF then return end
    peers[p.script] = { v = tonumber(p.v) or 0, build = tonumber(p.build) or 0 }
    if here and not p.answer then hello("hello", true) end
    elect()
    -- A copy that just came (its mod started or was reloaded): its mod sends the section only once asked.
    if owner and not p.answer then ev.emit("vicegarage.app.ask", { v = V }) end
end)
ev.on("vicegarage.app.bye", function(p: any)
    if type(p) ~= "table" or type(p.script) ~= "string" or p.script == SELF then return end
    peers[p.script] = nil
    elect()
end)
ev.on("vicegarage.app.section", function(p: any)
    if not owner or type(p) ~= "table" or type(p.mod) ~= "string" or type(p.rows) ~= "table" then return end
    if (tonumber(p.v) or 0) ~= V then return end
    sections[p.mod] = p
    refresh()
end)

vise.on_tick(function(dt: number)
    if not owner then return end
    if UI then UI.tick(dt) end
    if not app then
        wait -= dt
        if wait > 0 then return end
        wait = 5
        if type(g) ~= "table" or not g.available() then return end
        if not picture then
            local k, why = g.picture_load(ICON)
            if type(k) ~= "string" then
                if not toldIcon then say("no icon: " .. tostring(why)) end
                toldIcon, wait = true, 60  -- tried again each minute, said once
                return
            end
            picture = k
        end
        local id = g.phone.app_add("vicegarage", "ViceGarage", picture)
        if type(id) == "number" then app = id say("on the phone") end
        return
    end
    if notice then
        local slot = g.page_poll(notice)
        if type(slot) == "number" and slot > 0 then g.page_close(notice) notice = nil end
        return
    end
    local shown = asking or (page ~= nil and UI.is_open(page))
    if g.phone.app_poll(app) == app and not shown then open() end
    if shown then
        local call = require("ui_kit_draw").native_call
        for _, h in ipairs(PHONE_KEYS) do pcall(call, "PAD::DISABLE_CONTROL_ACTION", "i32,u32,b->", 0, h, false) end
    end
end)

vise.on_unload(function(_why: string)
    close()
    if notice then g.page_close(notice) end
    if app then g.phone.app_remove(app) end
    if here then hello("bye") end
end)

ev.emit("vicegarage.app.mine", { v = V, mod = MOD })  -- is our plugin here? It answers with "here"
