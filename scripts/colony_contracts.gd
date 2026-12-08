class_name ColonyContracts
extends RefCounted

## Guided onboarding milestones, repeatable Colony Contracts, and Credit Supply Shop.

const MILESTONES: Array[Dictionary] = [
	{
		"id": "chop_tree",
		"title": "First Clearing",
		"desc": "Fell 1 tree using [3] Axe & Hammer.",
		"target": 1,
		"rp": 10,
		"credits": 20,
	},
	{
		"id": "till_plant",
		"title": "Break Ground",
		"desc": "Dig furrows [1] and plant 3 seeds [4].",
		"target": 3,
		"rp": 15,
		"credits": 25,
	},
	{
		"id": "first_harvest",
		"title": "First Harvest",
		"desc": "Harvest a mature crop with [E] Interact.",
		"target": 1,
		"rp": 20,
		"credits": 40,
	},
	{
		"id": "dig_terrain",
		"title": "Earthworks",
		"desc": "Hold [1] Digger (or Shift+Click) to dig 1 terrain block.",
		"target": 1,
		"rp": 20,
		"credits": 35,
	},
	{
		"id": "build_infra",
		"title": "Homestead & Water",
		"desc": "Build any structure ([5..9] + [B] Kits).",
		"target": 1,
		"rp": 25,
		"credits": 50,
	},
]

const CONTRACT_TEMPLATES: Array[Dictionary] = [
	{"id": "wheat_order", "title": "Bakery Grain Order", "kind": "crop", "crop_type": 1, "item_name": "Wheat", "amount": 5, "credits": 45, "rp": 15},
	{"id": "corn_order", "title": "Sweetcorn Rationing", "kind": "crop", "crop_type": 2, "item_name": "Corn", "amount": 4, "credits": 50, "rp": 18},
	{"id": "soy_order", "title": "Protein Supply", "kind": "crop", "crop_type": 3, "item_name": "Soy", "amount": 4, "credits": 55, "rp": 20},
	{"id": "carrot_order", "title": "Root Cellar Stock", "kind": "crop", "crop_type": 4, "item_name": "Carrot", "amount": 5, "credits": 45, "rp": 15},
	{"id": "potato_order", "title": "Colony Starch Reserve", "kind": "crop", "crop_type": 5, "item_name": "Potato", "amount": 5, "credits": 50, "rp": 18},
	{"id": "timber_order", "title": "Outpost Timber Levy", "kind": "wood", "crop_type": 0, "item_name": "Wood", "amount": 6, "credits": 40, "rp": 12},
	{"id": "rock_order", "title": "Foundation Stone", "kind": "voxel", "item_id": 1006, "item_name": "Rock", "amount": 4, "credits": 55, "rp": 20},
	{"id": "dirt_order", "title": "Terrace Loam", "kind": "voxel", "item_id": 1005, "item_name": "Dirt", "amount": 5, "credits": 35, "rp": 12},
]

const SHOP_ITEMS: Array[Dictionary] = [
	{"id": "rations", "name": "Field Rations (+50 Stamina)", "cost": 25},
	{"id": "timber", "name": "Timber Crate (+8 Wood)", "cost": 40},
	{"id": "ramps", "name": "Ramp Kit (+6 Ramp +X)", "cost": 35},
	{"id": "grant", "name": "Research Grant (+30 RP)", "cost": 75},
]


static func get_active_milestone(completed_ids: Array[String]) -> Dictionary:
	for m in MILESTONES:
		if not completed_ids.has(str(m["id"])):
			return m.duplicate(true)
	return {}


static func generate_daily_contracts(seed_val: int, day_num: int, count: int = 3) -> Array[Dictionary]:
	var rng := RandomNumberGenerator.new()
	rng.seed = hash(Vector2i(seed_val, day_num * 97 + 13))
	var pool := CONTRACT_TEMPLATES.duplicate(true)
	var out: Array[Dictionary] = []
	for i in range(mini(count, pool.size())):
		var pick := rng.randi_range(0, pool.size() - 1)
		var c: Dictionary = pool[pick]
		pool.remove_at(pick)
		c["slot"] = i
		out.append(c)
	return out
