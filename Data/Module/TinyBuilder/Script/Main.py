import CubeEngine
import Game
import KeyConfig
import math
from enum import Enum
EVENT_TYPE_K_RELEASE = 0
EVENT_TYPE_K_PRESS = 1
EVENT_TYPE_M_RELEASE = 2
EVENT_TYPE_M_PRESS = 3
EVENT_TYPE_M_MOVE = 4
EVENT_TYPE_K_CHAR_INPUT = 5
EVENT_TYPE_M_SCROLL = 6

GAME_PART_BLOCK = 0
GAME_PART_CYLINDER = 1
GAME_PART_LIFT = 2
GAME_PART_CONTROL = 3
GAME_PART_THRUSTER = 4
GAME_PART_CANNON = 5
GAME_PART_BEARING = 6
GAME_PART_SPRING = 7
SPECIAL_PART_PAINTER = 8
SPECIAL_PART_DIGGER = 9
GAME_PART_BUTTON = 10
GAME_PART_SWITCH = 11
SPECIAL_PART_FPGUN = 12
GAME_PART_NOT_VALID = 9999





class WindowType(Enum):
	INVENTORY = 0,
	NODE_EDITOR = 1,
	VEHICLE_FILE_BROWSER = 2,
	RESUME_MENU = 3,
	HELP_PAGE =4 ,
	ATTRIBUTE_WINDOW =5 ,
	PAINTER = 6,

class GameState():
	m_currIndex = 1
	lift_state = 0
	isOpenTestWindow = True
	testIcon = None
	g_blockRotate = 0
	g_blockAttachIndex = 0
	m_isDragingInventory = False
	m_inventory = []
	m_itemSlots = {}
	currentSelectedItem = None
	m_isControlKeyPress = False
	m_isHoldButton = None
	oldPlayerPos = None

#init
def onEngineInit():
	print("Python init")
	GameState.testIcon = CubeEngine.TextureMgr.shared().getByPathSimple("UITexture/Icon/icons8-border-none-96.png")
	print ("hehehehe", GameState.testIcon)

test_var = 21
localTestVar = 4
#ui update
def handleUIUpdate(dt):
	if Game.GameWorld.shared().getCurrentState() == Game.GAME_STATE_RUNNING:
		if not Game.GameUISystem.shared().isVisible():
			#除了物品栏之外，没有其他界面打开的时候，才画底部的Hud
			# if not Game.GameUISystem.shared():isAnyShow() or Game.GameUISystem.shared():isOpenAssetEditor() :
				
			# 
			#drawHud()
			updateLifting(dt)
		# elif GameWorld.shared():getCurrentState() == CPP_GAME.GAME_STATE_MAIN_MENU :
		# 	drawEntryInterface()



# inventory

class SlotObj():
	def __init__(self, target):
		self.target = target

for i in range(0, 7):
	GameState.m_itemSlots[i] = SlotObj(None)

GameState.m_itemSlots[0].target = "Lift"
GameState.m_itemSlots[1].target = "Block"
GameState.m_itemSlots[2].target = "Seat"
GameState.m_itemSlots[3].target = "Bearing"
GameState.m_itemSlots[4].target = "WheelOffRoad-Medium"

def updateLifting(dt):
	if GameState.lift_state != 0:
		lift = Game.BuildingSystem.shared().getLift()
		if lift != None:
			lift.liftUp(GameState.lift_state * dt * 2.0)

def InitInventory():
	inventoryAmount = Game.GameItemMgr.shared().getItemAmount()
	print("inventoryAmount", inventoryAmount)
	for i in range(0, inventoryAmount):
		item = Game.GameItemMgr.shared().getItemByIndex(i)
		print("the Item Name",item.m_name,"the item type",item.getTypeInInt())
		ItemClassData = "PlaceableBlock"
		if item.isSpecialFunctionItem():
			ItemClassData = "SpeicalBlock"
		itemTable = {"name" : item.m_name, 
					"ItemClass" : ItemClassData, 
					"ItemType" : item.getTypeInInt(), 
					"desc" : item.m_desc, 
					"ThumbNail" : item.getThumbNailTextureId()
					}
		GameState.m_inventory.append(itemTable)
	print("initInventory finish", inventoryAmount)

def on_game_start():
	InitInventory()
	player = Game.GameWorld.shared().getPlayer()
	# choose a empty slot as init selected
	for k, v in GameState.m_itemSlots.items():
		if v.target == None:
			GameState.m_currIndex = k
			break
	player.setCurrSelected("")



def findItemNameByIdx(id):
	return Game.GameItemMgr.shared().getItemByIndex(id)


def findItemByName(name):
	return Game.GameItemMgr.shared().getItem(name)




def onKeyPress(input_event):
	player = Game.GameWorld.shared().getPlayer()
	if input_event.keycode == KeyConfig.TZW_KEY_UP :
		GameState.lift_state = 1
	elif input_event.keycode == KeyConfig.TZW_KEY_DOWN :
		GameState.lift_state = -1
	elif input_event.keycode == KeyConfig.TZW_KEY_E :
		if Game.BuildingSystem.shared().getCurrentControlPart() == None :
			result = Game.BuildingSystem.shared().rayTestPart(player.getPos(), player.getForward(), 10)
			if result and Game.BuildingSystem.shared().getGamePartTypeInt(result) == GAME_PART_BUTTON :
				player.pressButton(result)
				GameState.m_isHoldButton = result
			elif result and Game.BuildingSystem.shared().getGamePartTypeInt(result) == GAME_PART_SWITCH :
				# player:pressButton(result)
				GameState.m_isHoldButton = result
			
		
	elif input_event.keycode == KeyConfig.TZW_KEY_LEFT_CONTROL :
		GameState.m_isControlKeyPress = True
	
def onKeyRelease(input_event):
	player = Game.GameWorld.shared().getPlayer()
	isKeyPress = False
	if Game.GameUISystem.shared().hasTextFocus() :
		return
	if input_event.keycode == KeyConfig.TZW_KEY_1 :
		GameState.m_currIndex = 0
		isKeyPress = True
	elif input_event.keycode == KeyConfig.TZW_KEY_2 :
		GameState.m_currIndex = 1
		isKeyPress = True
	elif input_event.keycode == KeyConfig.TZW_KEY_3 :
		GameState.m_currIndex = 2
		isKeyPress = True
	elif input_event.keycode == KeyConfig.TZW_KEY_4 :
		GameState.m_currIndex = 3
		isKeyPress = True
	elif input_event.keycode == KeyConfig.TZW_KEY_5 :
		GameState.m_currIndex = 4
		isKeyPress = True
	elif input_event.keycode == KeyConfig.TZW_KEY_6 :
		GameState.m_currIndex = 5
		isKeyPress = True
	elif input_event.keycode == KeyConfig.TZW_KEY_7 :
		GameState.m_currIndex = 6
		isKeyPress = True
	elif input_event.keycode == KeyConfig.TZW_KEY_8 :
		GameState.m_currIndex = 7
		isKeyPress = True
	elif input_event.keycode == KeyConfig.TZW_KEY_LEFT_CONTROL :
		GameState.m_isControlKeyPress = False
	elif input_event.keycode == KeyConfig.TZW_KEY_UP :
		GameState.lift_state = GameState.lift_state - 1
	elif input_event.keycode == KeyConfig.TZW_KEY_DOWN :
		GameState.lift_state = GameState.lift_state + 1
	elif input_event.keycode == KeyConfig.TZW_KEY_Q :
		print("switch attachment")
		player.getPreviewItem().switchAttachment()
	elif input_event.keycode == KeyConfig.TZW_KEY_R :
		if GameState.m_isControlKeyPress :
			GameState.g_blockRotate = GameState.g_blockRotate + 45
		else:
			GameState.g_blockRotate = GameState.g_blockRotate - 45
		
		if GameState.g_blockRotate >= 360 :
			GameState.g_blockRotate = 0
		elif GameState.g_blockRotate < 0 :
			GameState.g_blockRotate = GameState.g_blockRotate + 360
		
		player.setPreviewAngle(GameState.g_blockRotate)
	elif input_event.keycode == KeyConfig.TZW_KEY_F :
		if Game.BuildingSystem.shared().getCurrentControlPart() == None :
			result = Game.BuildingSystem.shared().rayTestPartAny(player.getPos(), player.getForward(), 10)
			#轴承翻转
			if result and Game.BuildingSystem.shared().getGamePartTypeInt(result) == GAME_PART_BEARING :
				Game.BuildingSystem.shared().flipBearing(result);
			#打开节点编辑器
			elif result and Game.BuildingSystem.shared().getGamePartTypeInt(result) == GAME_PART_CONTROL :
				Game.GameUISystem.shared().openNodeEditor(result);
			
		
	elif input_event.keycode == KeyConfig.TZW_KEY_E :
		if Game.BuildingSystem.shared().getCurrentControlPart() == None :
			if GameState.m_isHoldButton != None :
				if Game.BuildingSystem.shared().getGamePartTypeInt(GameState.m_isHoldButton) == GAME_PART_BUTTON :
					player.releaseButton(GameState.m_isHoldButton)
				elif Game.BuildingSystem.shared().getGamePartTypeInt(GameState.m_isHoldButton) == GAME_PART_SWITCH :
					player.releaseSwitch(GameState.m_isHoldButton)
				
				GameState.m_isHoldButton = None
			else:
				result = Game.BuildingSystem.shared().rayTestPart(player.getPos(), player.getForward(), 10)
				if result and Game.BuildingSystem.shared().getGamePartTypeInt(result) == GAME_PART_CONTROL :
					GameState.oldPlayerPos = player.getPos()
					Game.BuildingSystem.shared().setCurrentControlPart(result)
				elif result and Game.BuildingSystem.shared().getGamePartTypeInt(result) == GAME_PART_LIFT :
					Game.GameUISystem.shared().setIsFileBroswerOpen(True)
				else:
					player.openCurrentPartInspectMenu();
				
			
		else:
			player.setPos(GameState.oldPlayerPos)
			Game.BuildingSystem.shared().setCurrentControlPart(None)
		
	
	if isKeyPress :
		notifySelectItem()

def notifySelectItem():
	player = Game.GameWorld.shared().getPlayer()
	if GameState.m_itemSlots[GameState.m_currIndex].target:
		player.setCurrSelected(GameState.m_itemSlots[GameState.m_currIndex].target)
	else:
		player.setCurrSelected("")

def checkIsNormalPart(itemType):
	constrainType = {GAME_PART_BEARING, GAME_PART_SPRING}
	isNormal = True
	for v in constrainType:
		if v == itemType:
			isNormal = False
			break
	  
	
	return isNormal


def placeItem(item):
	print ("placeItem"+ str(item.getTypeInInt()))
	player = Game.GameWorld.shared().getPlayer()
	result = Game.BuildingSystem.shared().rayTest(player.getPos(), player.getForward(), 10)
	if checkIsNormalPart(item.getTypeInInt()) :
		aBlock = Game.BuildingSystem.shared().createPart(item.getTypeInInt(), item.m_name)
		
		if result == None :
			resultPos = Game.BuildingSystem.shared().hitTerrain(player.getPos(), player.getForward(), 10)
			if resultPos.y > -99999 :
				print("place and create static")
				Game.BuildingSystem.shared().placeGamePartStatic(aBlock, resultPos)
			
		else:
			print("degree "+  str(GameState.g_blockRotate))
			Game.BuildingSystem.shared().attachGamePart(aBlock, result, GameState.g_blockRotate, aBlock.getPrettyAttach(result, player.getPreviewItem().getCurrAttachment()))
			GameState.g_blockRotate = 0 #reset
			player.setPreviewAngle(GameState.g_blockRotate)
		
	else:
		if result == None :
			print(": nothing")
		else:
			if item.getTypeInInt() == GAME_PART_BEARING :
				Game.BuildingSystem.shared().placeBearingToAttach(result, item.m_name)
			elif item.getTypeInInt() == GAME_PART_SPRING :
				Game.BuildingSystem.shared().placeSpringToAttach(result, item.m_name)
			
		
	


def handleItemPrimaryUse(item):
	player = Game.GameWorld.shared().getPlayer()
	if (not item.isSpecialFunctionItem()) :
		placeItem(item)
	elif item.getTypeInInt() == GAME_PART_LIFT :
		result = Game.BuildingSystem.shared().rayTestPart(player.getPos(), player.getForward(), 10)
		lift = Game.BuildingSystem.shared().getLift()
		if lift:
			if result != None and  result != lift and result.getVehicle() != lift.m_effectedIslandGroup:
				Game.BuildingSystem.shared().liftStore(result)#传送收纳
			elif result != None and result.getVehicle() == lift.m_effectedIslandGroup:
				Game.BuildingSystem.shared().removeLiftPart()#载具放下
		else:
			if result:
				Game.BuildingSystem.shared().liftStore(result)#预览收纳
			else:
				resultPos = Game.BuildingSystem.shared().hitTerrain(player.getPos(), player.getForward(), 10)
				if resultPos.y > -99999 :
					Game.BuildingSystem.shared().placeLiftPart(resultPos)#升降机放置


		
	elif (item.getTypeInInt() == SPECIAL_PART_PAINTER) : #paint the object
		player.paint()
	elif (item.getTypeInInt() == SPECIAL_PART_DIGGER) : #dig the terrain
		Game.BuildingSystem.shared().terrainForm(player.getPos(), player.getForward(), 10, 0.8, 1.5)
	elif (item.getTypeInInt() == SPECIAL_PART_FPGUN) : #FP Gun
		player.getGun().shoot()
		#Game.BuildingSystem.shared().terrainForm(player.getPos(), player.getForward(), 10, 0.8, 3.0)
	
	player.updateCrossHairTipsInfo()


def handleItemSecondaryUse(item):
	player = Game.GameWorld.shared().getPlayer()
	if (not item.isSpecialFunctionItem() or item.getTypeInInt() == GAME_PART_LIFT) :
		result = Game.BuildingSystem.shared().rayTestPart(player.getPos(), player.getForward(), 10)
		if result :
			player.removePart(result)
		
	elif (item.getTypeInInt() == SPECIAL_PART_PAINTER) : #paint the object
		Game.GameUISystem.shared().setPainterShow(True)
	elif (item.getTypeInInt() == SPECIAL_PART_DIGGER) : #dig the terrain
		Game.BuildingSystem.shared().terrainForm(player.getPos(), player.getForward(), 10, -0.8, 1.5)
	elif (item.getTypeInInt() == SPECIAL_PART_FPGUN) : #FP Gun
		player.getGun().toggleADS(True)
	player.updateCrossHairTipsInfo()


def getItemFromSlotIndex():
	return findItemByName(GameState.m_itemSlots[GameState.m_currIndex].target)


def getItemFromSpecifiedSlotIndex(index):
	return findItemByName(GameState.m_itemSlots[index].target)


def onMouseRelease(input_event):
	if not Game.BuildingSystem.shared().isIsInXRayMode() :
		item = getItemFromSlotIndex()
		if item != None :
			if input_event.arg == 0 : #left mouse
				handleItemPrimaryUse(item)
			elif input_event.arg == 1 : #right mouse
				handleItemSecondaryUse(item)
	else:
		print("xray mode can not place")
	

def onMouseScroll(input_event):
	slotSize = len(GameState.m_itemSlots)
	if(int(input_event.offset.y) == 1):
		GameState.m_currIndex += 1;
		GameState.m_currIndex %= slotSize
	elif(int(input_event.offset.y) == -1):
		GameState.m_currIndex -= 1;
		GameState.m_currIndex += slotSize
		GameState.m_currIndex %= slotSize
	notifySelectItem()

#input event
def onEngineInputEvent(input_event):
	if Game.GameUISystem.shared().isAnyShow() :
		return
	else:
		if Game.GameWorld.shared().getCurrentState() == Game.GAME_STATE_RUNNING :
			if input_event.type == EVENT_TYPE_K_RELEASE : 
				onKeyRelease(input_event)
			elif input_event.type == EVENT_TYPE_K_PRESS : 
				onKeyPress(input_event)
			elif input_event.type == EVENT_TYPE_M_RELEASE : 
				onMouseRelease(input_event)
			elif input_event.type == EVENT_TYPE_M_SCROLL :
				onMouseScroll(input_event)