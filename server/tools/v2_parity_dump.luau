--!strict
-- Parity reference for the C++ port (~/W2F/work2fight/server/src/v2): random fights with the real data (every champion,
-- specials, monsters, items, traits, side contexts), written as setups.json + a canonical text log per fight.
-- The C++ test runs the same setups and must produce the same text, line for line.
-- Usage: copy this file to ~/W2F/w2f-roblox/tools/parity_dump.luau (it requires that repo's engine), then
--   cd ~/W2F/w2f-roblox && lune run tools/parity_dump <outDir> [fights]
-- and compare: ./build/w2f_v2_parity data/v2 <outDir>. The committed fixture tests/data/v2_parity = 300 fights
-- (setups.json + `w2f_v2_parity --hash <outDir>/expected.txt expected.fnv`).
local fs = require("@lune/fs")
local process = require("@lune/process")
local serde = require("@lune/serde")

local CombatSimulator = require("../src/Shared/Engine/CombatSimulator")
local Data = require("../src/Shared/Data")
local Rng = require("../src/Shared/Engine/Rng")
local Types = require("../src/Shared/Engine/Types")

local outDir = process.args[1] or "parity"
local FIGHTS = tonumber(process.args[2] or "300") :: number

-- Canonical text: tables in sorted-key order (same as CombatLog's checksum text).
local function serialize(value: any, out: { string })
	local kind = type(value)
	if kind == "table" then
		local keys: { any } = {}
		for k in value do
			table.insert(keys, k)
		end
		table.sort(keys, function(a, b)
			return tostring(a) < tostring(b)
		end)
		table.insert(out, "{")
		for _, k in keys do
			table.insert(out, tostring(k))
			table.insert(out, "=")
			serialize(value[k], out)
			table.insert(out, ",")
		end
		table.insert(out, "}")
	elseif kind == "boolean" then
		table.insert(out, if value then "1" else "0")
	else
		table.insert(out, tostring(value))
	end
end
local function text(value: any): string
	local parts: { string } = {}
	serialize(value, parts)
	return table.concat(parts)
end

local champions: { [number]: Types.ChampionDef } = {}
local pool: { number } = {}
for _, id in Data.championIds do
	champions[id] = Data.champions[id]
	table.insert(pool, id)
end
local specialIds: { number } = {}
for id, def in Data.specials do
	champions[id] = def
	table.insert(specialIds, id)
end
table.sort(specialIds)
local monsterIds: { number } = {}
for id, def in Data.monsters do
	champions[id] = def
	table.insert(monsterIds, id)
end
table.sort(monsterIds)

local moduleIds: { string } = {}
for _, m in (Data.traits.Hexagon.modules or {}) do
	table.insert(moduleIds, m.id)
end
local TEAM_MODS: { { [string]: number }? } = { nil, { damageAmp = 10 }, { attackSpeed = 15, armor = 10 }, { manaRegen = 2 } }

local function randomBoard(rng: Rng.Rng, firstRow: number, items: boolean, monsters: boolean): { Types.Placement }
	local cells: { { number } } = {}
	for y = firstRow, firstRow + 3 do
		for x = 0, 6 do
			table.insert(cells, { x, y })
		end
	end
	local board: { Types.Placement } = {}
	for _ = 1, rng:Range(3, 9) do
		local pick = table.remove(cells, rng:Range(1, #cells)) :: { number }
		local star = 1
		if rng:Chance(30) then
			star = 2
		end
		if rng:Chance(8) then
			star = 3
		end
		local champion = pool[rng:Range(1, #pool)]
		if monsters then
			champion = monsterIds[rng:Range(1, #monsterIds)]
		elseif rng:Chance(8) then
			champion = specialIds[rng:Range(1, #specialIds)]
		end
		local carried: { number } = {}
		if items then
			for _ = 1, rng:Range(0, 3) do
				table.insert(carried, Data.itemIds[rng:Range(1, #Data.itemIds)])
			end
		end
		local p: Types.Placement = { champion = champion, star = star, x = pick[1], y = pick[2], items = carried }
		if rng:Chance(5) then
			p.bonusHealth = rng:Range(10, 200)
		end
		table.insert(board, p)
	end
	return board
end

local function randomSide(rng: Rng.Rng): Types.SideContext
	local paths: { string? } = { nil, "Enlightenment", "Prosperity" }
	local modules: { string } = {}
	for _, id in moduleIds do
		if rng:Chance(30) then
			table.insert(modules, id)
		end
	end
	return {
		level = rng:Range(1, 10),
		seliniPath = paths[rng:Range(1, 3)],
		seliniGold = rng:Range(0, 60),
		modules = modules,
		teamMods = TEAM_MODS[rng:Range(1, #TEAM_MODS)],
	}
end

if not fs.isDir(outDir) then
	fs.writeDir(outDir)
end
local setups = {}
local logLines: { string } = {}
for seed = 1, FIGHTS do
	local rng = Rng.new(seed * 104729):Stream("parity")
	local full = seed % 4 ~= 1
	local monsters = seed % 10 == 0
	local setup: Types.Setup = {
		boardA = randomBoard(rng, 0, full, false),
		boardB = randomBoard(rng, 4, full and not monsters, monsters),
		seed = seed * 7919 + 13,
		champions = champions,
		traits = if full then Data.traits else nil,
		items = Data.items,
		sides = if full then { A = randomSide(rng), B = if monsters then nil else randomSide(rng) } else nil,
	}
	table.insert(setups, {
		seed = setup.seed,
		boardA = setup.boardA,
		boardB = setup.boardB,
		traits = full,
		sides = setup.sides,
	})
	local log = CombatSimulator.Simulate(setup)
	table.insert(logLines, `FIGHT {seed}`)
	for _, u in log.units do
		table.insert(logLines, "U " .. text(u))
	end
	for _, e in log.events do
		table.insert(logLines, "E " .. text(e))
	end
	table.insert(
		logLines,
		`R winner={log.winner} reason={log.reason} end={log.endTick} survivors={log.survivors.A},{log.survivors.B}`
	)
	table.insert(logLines, "T " .. text(log.traits))
end
fs.writeFile(`{outDir}/setups.json`, serde.encode("json", setups, true))
fs.writeFile(`{outDir}/expected.txt`, table.concat(logLines, "\n") .. "\n")
print(`parity: {FIGHTS} fights, {#logLines} lines -> {outDir}`)
