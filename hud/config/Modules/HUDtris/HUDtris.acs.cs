// !!!!!!!!!! HUDtris 1.1 -> Tetris-like game for Tribes <- 6/20/99 !!!!!!!!!!!
// (Ported to the Tribes 1.40 config, 2026-12-06: see the "1.40 PORT" notes.
//  The install notes below are the 1.11 originals and do not apply: this file
//  autoloads from config\Modules\HUDtris.)
// 
// By:
//    Cowboy
//    cowboy@planetstarsiege.com
//    http://www.planetstarsiege.com/cowboy/
//    ICQ# 31184463
// 
// Requires Presto Pack 0.93+, Zear's NewOpts supported & STRONGLY recommended!
//
// Get NewOpts here: http://www.cetisp.com/~thammock/scripts/
//
// !!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!
// 
// Installation notes:
// 
// Unzip file to your tribes directory! All the files will be put in the right
// places!
//
// (HUDtris.cs and HUDtris.vol go into tribes\config\cowboy\ directory)
//
// Add the line Include("cowboy\\HUDtris.cs"); to your Autoexec.cs line after
// the exec("presto\\install.cs"); line...
//
// (and after the Include("NewOpts\\install.cs"); line if that's installed)
//
// If you have NewOpts installed, set your keys in the HUDtris Options Page!
// Otherwise, set these to whatever you want down below in the 'Key Bindings'
// section...
//
// !!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!
//
// Gameplay / notes:
//
// You should know how to play this! Good luck!
//
// !!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!
//
// I had NO access to any Tetris source code, I just saw a few sites on the WEB
// about it! http://synergy.design.ucla.edu/gallery/kobashik/tetris/tetris.html
// seems to be the coolest! http://www.geocities.com/Hollywood/2430/tetris.html
// is another site concerned with the Tetris Company's actions to remove *ALL*
// shareware and freeware Tetris-like games from the public domain based only
// on a 'look-and-feel' basis!
// 
// (c) 1999 Cowboy, whatever... I hope you enjoy this, and all that I ask is 
// that you give me props for it.. enjoy!
//
// disclaimer: all trademarks belong to their respective owners.
//
// !!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!
//
// 1.40 PORT (config\Modules\HUDtris): Presto Pack and NewOpts are not used. The
// Presto HUD layer is replaced by the small HUDtris:: shim below, built on the
// 1.40 config's Core\Hud.cs. Art is PNG under Modules\HUDtris. Game logic is
// unchanged except where marked "1.40 PORT".
//
// Key Bindings. The toggle is always live in game. The move keys live in their
// own action map that is pushed only while HUDtris is shown, so your normal
// binds for these keys work again when it is hidden.
// Modifier for the toggle: "", alt, control or shift.
$HUDtris:KeyToggleMod = alt;
$HUDtris:KeyToggle = "t";
$HUDtris:KeyLeft = "left";
$HUDtris:KeyRight = "right";
$HUDtris:KeyDown = "down";
$HUDtris:KeyRotate = "up";

// Default screen position as a fraction of the free space (1 0.5 = right edge,
// centred vertically, like Presto's "100%" "50%"). Drag it in HUD edit mode to
// move it; the 1.40 config remembers the dragged position.
$HUDtris:DefaultFracPos = "1 0.5 0";

// !!!!!!! ----- end user editable section ----- !!!!!!!
//
// go away! nothing you could possibly want is in here..

// 1.40 PORT: Presto HUD shim. One HUD only, named HUDtris::Container.
$HUDtris::Art = "Modules/HUDtris/";

function HUDtris::AddObject(%class, %x, %y, %width, %height) {
	%name = "HUDtris::Obj" @ $HUDtris::ObjCount;
	$HUDtris::ObjCount++;
	%obj = newObject(%name, %class, %x, %y, %width, %height);
	if (%obj != 0)
		Hud::Add("HUDtris::Container", %name);
	return %obj;
}

function HUDtris::SetUpdateFunc(%func) {
	$HUDtris::UpdateFunc = %func;
}

function HUDtris::GetDisplayed() {
	return $HUDtris::Awake && Control::getVisible("HUDtris::Container");
}

// Presto's update loop: call the update function, reschedule after the
// number of seconds it returns.
function HUDtris::Tick() {
	if (!HUDtris::GetDisplayed())
		return;
	%timer = eval($HUDtris::UpdateFunc @ "();");
	if (%timer > 0)
		Schedule::Add("HUDtris::Tick();", %timer);
}

function HUDtris::Wake() {
	$HUDtris::Awake = true;
	// back from another screen (command map, inventory...): Sleep popped the keys
	if (Control::getVisible("HUDtris::Container"))
		HUDtris::KeysOn();
	HUDtris::Tick();
}

function HUDtris::Sleep() {
	Schedule::Cancel("HUDtris::Tick();");
	$HUDtris::Awake = false;
	HUDtris::KeysOff();
}

function HUDtris::KeysOn() {
	if (!$HUDtris::KeysPushed) {
		pushActionMap("hudtris.sae");
		$HUDtris::KeysPushed = true;
	}
}

function HUDtris::KeysOff() {
	$HUDtris::Moving[left] = 0;
	$HUDtris::Moving[right] = 0;
	$HUDtris::Moving[down] = 0;
	if ($HUDtris::KeysPushed) {
		popActionMap("hudtris.sae");
		$HUDtris::KeysPushed = false;
	}
}

function HUDtris::Toggle() {
	%show = !Control::getVisible("HUDtris::Container");
	Control::setVisible("HUDtris::Container", %show);
	if (%show) {
		HUDtris::KeysOn();
		HUDtris::Tick();
	}
	else
		HUDtris::KeysOff();
}

// markup for one block: colour 0 (or none) is an empty, transparent cell
function HUDtris::BlockMarkup(%color) {
	%name = $HUDtris::Color[%color];
	if (%name == "")
		return "";
	return "<B0,0:" @ $HUDtris::Art @ "HUDtris" @ %name @ ".png>";
}

// just stuff to help me organize the HUD
$HUDtris::BlockSize = 10;
$HUDtris::Columns = 10;
$HUDtris::Rows = 20;
$HUDtris::BoardXoffset = 20;
$HUDtris::BoardYoffset = 60;
$HUDtris::StuffXoffset = 140;
$HUDtris::StuffYoffset = 60;

// score for dropping lines
// depends on how many lines are dropped at once
$HUDtris::ScoreValue[0] = 1;
$HUDtris::ScoreValue[1] = 10;
$HUDtris::ScoreValue[2] = 30;
$HUDtris::ScoreValue[3] = 70;
$HUDtris::ScoreValue[4] = 200;

// set the delay times for each level
$HUDtris::LevelValue[0] = 10;
$HUDtris::LevelValue[1] = 10;
$HUDtris::LevelValue[2] = 9;
$HUDtris::LevelValue[3] = 9;
$HUDtris::LevelValue[4] = 8;
$HUDtris::LevelValue[5] = 7;
$HUDtris::LevelValue[6] = 6;
$HUDtris::LevelValue[7] = 5;
$HUDtris::LevelValue[8] = 4;
$HUDtris::LevelValue[9] = 3;
$HUDtris::LevelValue[10] = 2;

// define colors (for block bitmaps)
//
// notice if you set $HUDtris::Color[0] = Black; it uses the black 'block' i
// made... I prefer it transparent though, so i just use a bogus bitmap name
// 1.40 PORT: empty instead of a bogus name (no failed bitmap load per cell)
$HUDtris::Color[0] = "";
$HUDtris::Color[1] = Blue;
$HUDtris::Color[2] = Green;
$HUDtris::Color[3] = Red;
$HUDtris::Color[4] = Cyan;
$HUDtris::Color[5] = Magenta;
$HUDtris::Color[6] = Yellow;
$HUDtris::Color[7] = White;

// define image tables for tetrads
//
// kinda like arrays...
$HUDtris::Shape[0,0,0] = 0;
$HUDtris::Shape[0,0,1] = 0;
$HUDtris::Shape[0,0,2] = 0;
$HUDtris::Shape[0,0,3] = 0;
$HUDtris::Shape[0,1,0] = 0;
$HUDtris::Shape[0,1,1] = 1;
$HUDtris::Shape[0,1,2] = 1;
$HUDtris::Shape[0,1,3] = 0;
$HUDtris::Shape[0,2,0] = 0;
$HUDtris::Shape[0,2,1] = 1;
$HUDtris::Shape[0,2,2] = 1;
$HUDtris::Shape[0,2,3] = 0;
$HUDtris::Shape[0,3,0] = 0;
$HUDtris::Shape[0,3,1] = 0;
$HUDtris::Shape[0,3,2] = 0;
$HUDtris::Shape[0,3,3] = 0;

$HUDtris::Shape[1,0,0] = 0;
$HUDtris::Shape[1,0,1] = 2;
$HUDtris::Shape[1,0,2] = 0;
$HUDtris::Shape[1,0,3] = 0;
$HUDtris::Shape[1,1,0] = 0;
$HUDtris::Shape[1,1,1] = 2;
$HUDtris::Shape[1,1,2] = 0;
$HUDtris::Shape[1,1,3] = 0;
$HUDtris::Shape[1,2,0] = 0;
$HUDtris::Shape[1,2,1] = 2;
$HUDtris::Shape[1,2,2] = 2;
$HUDtris::Shape[1,2,3] = 0;
$HUDtris::Shape[1,3,0] = 0;
$HUDtris::Shape[1,3,1] = 0;
$HUDtris::Shape[1,3,2] = 0;
$HUDtris::Shape[1,3,3] = 0;

$HUDtris::Shape[2,0,0] = 0;
$HUDtris::Shape[2,0,1] = 0;
$HUDtris::Shape[2,0,2] = 3;
$HUDtris::Shape[2,0,3] = 0;
$HUDtris::Shape[2,1,0] = 0;
$HUDtris::Shape[2,1,1] = 0;
$HUDtris::Shape[2,1,2] = 3;
$HUDtris::Shape[2,1,3] = 0;
$HUDtris::Shape[2,2,0] = 0;
$HUDtris::Shape[2,2,1] = 3;
$HUDtris::Shape[2,2,2] = 3;
$HUDtris::Shape[2,2,3] = 0;
$HUDtris::Shape[2,3,0] = 0;
$HUDtris::Shape[2,3,1] = 0;
$HUDtris::Shape[2,3,2] = 0;
$HUDtris::Shape[2,3,3] = 0;

$HUDtris::Shape[3,0,0] = 0;
$HUDtris::Shape[3,0,1] = 0;
$HUDtris::Shape[3,0,2] = 0;
$HUDtris::Shape[3,0,3] = 0;
$HUDtris::Shape[3,1,0] = 0;
$HUDtris::Shape[3,1,1] = 4;
$HUDtris::Shape[3,1,2] = 0;
$HUDtris::Shape[3,1,3] = 0;
$HUDtris::Shape[3,2,0] = 4;
$HUDtris::Shape[3,2,1] = 4;
$HUDtris::Shape[3,2,2] = 4;
$HUDtris::Shape[3,2,3] = 0;
$HUDtris::Shape[3,3,0] = 0;
$HUDtris::Shape[3,3,1] = 0;
$HUDtris::Shape[3,3,2] = 0;
$HUDtris::Shape[3,3,3] = 0;

$HUDtris::Shape[4,0,0] = 0;
$HUDtris::Shape[4,0,1] = 5;
$HUDtris::Shape[4,0,2] = 0;
$HUDtris::Shape[4,0,3] = 0;
$HUDtris::Shape[4,1,0] = 0;
$HUDtris::Shape[4,1,1] = 5;
$HUDtris::Shape[4,1,2] = 0;
$HUDtris::Shape[4,1,3] = 0;
$HUDtris::Shape[4,2,0] = 0;
$HUDtris::Shape[4,2,1] = 5;
$HUDtris::Shape[4,2,2] = 0;
$HUDtris::Shape[4,2,3] = 0;
$HUDtris::Shape[4,3,0] = 0;
$HUDtris::Shape[4,3,1] = 5;
$HUDtris::Shape[4,3,2] = 0;
$HUDtris::Shape[4,3,3] = 0;

$HUDtris::Shape[5,0,0] = 0;
$HUDtris::Shape[5,0,1] = 6;
$HUDtris::Shape[5,0,2] = 0;
$HUDtris::Shape[5,0,3] = 0;
$HUDtris::Shape[5,1,0] = 0;
$HUDtris::Shape[5,1,1] = 6;
$HUDtris::Shape[5,1,2] = 6;
$HUDtris::Shape[5,1,3] = 0;
$HUDtris::Shape[5,2,0] = 0;
$HUDtris::Shape[5,2,1] = 0;
$HUDtris::Shape[5,2,2] = 6;
$HUDtris::Shape[5,2,3] = 0;
$HUDtris::Shape[5,3,0] = 0;
$HUDtris::Shape[5,3,1] = 0;
$HUDtris::Shape[5,3,2] = 0;
$HUDtris::Shape[5,3,3] = 0;

$HUDtris::Shape[6,0,0] = 0;
$HUDtris::Shape[6,0,1] = 0;
$HUDtris::Shape[6,0,2] = 7;
$HUDtris::Shape[6,0,3] = 0;
$HUDtris::Shape[6,1,0] = 0;
$HUDtris::Shape[6,1,1] = 7;
$HUDtris::Shape[6,1,2] = 7;
$HUDtris::Shape[6,1,3] = 0;
$HUDtris::Shape[6,2,0] = 0;
$HUDtris::Shape[6,2,1] = 7;
$HUDtris::Shape[6,2,2] = 0;
$HUDtris::Shape[6,2,3] = 0;
$HUDtris::Shape[6,3,0] = 0;
$HUDtris::Shape[6,3,1] = 0;
$HUDtris::Shape[6,3,2] = 0;
$HUDtris::Shape[6,3,3] = 0;

// HUD update function
function HUDtris::Update() {
	if ($HUDtris::Level > 10) // set delay
		%delay = 1;
	else
		%delay = $HUDtris::LevelValue[$HUDtris::Level];

	if (floor(getSimTime() * 20) % %delay == 0) {
		// move the piece down if possible, otherwise
		// lock it in place and get the next piece
		if (!HUDtris::CanMove(down)) {
			HUDtris::LockCurrentShape($HUDtris::X, $HUDtris::Y);
			HUDtris::DeleteLines();
			HUDtris::SetScore();
			HUDtris::ShowScore();
			if (HUDtris::PlaceShape())
				HUDtris::NextShape(floor(getRandom() * 100) % 7);
			else {
				HUDtris::WaitMode(); // you lose.. game over!
			}
			
		}
	}

	// 1.40 PORT: Presto's HUD::Display(HUDtris) only re-showed the frame; not needed
	return 0.05;
}

function HUDtris::MakeHUD() {
	// 1.40 PORT: build once; Core\Hud.cs attaches it to playGui and wakes it
	if ($HUDtris::Loaded)
		return;
	$HUDtris::Loaded = true;

	// make hud frame
	Hud::New("HUDtris::Container", 0, 0, 200, 280, HUDtris::Wake, HUDtris::Sleep);
	if ($pref::hudPositions["HUDtris::Container"] == "") {
		%frame = $Hud::Huds["HUDtris::Container"];
		%frame.fracPos = $HUDtris:DefaultFracPos;
	}
	Control::setVisible("HUDtris::Container", false);	// hidden until toggled, like Presto
	HUDtris::SetUpdateFunc(HUDtris::Update);

	// make background frame(s) for hud - making 1 big frame didn't work, as the
	// bitmap was too big for tribes to render reliably! So I broke it into 2 frames...
	$HUDtris::BackgroundTop = HUDtris::AddObject(FearGuiFormattedText, 2, 1, 198, 139);
	$HUDtris::BackgroundBottom = HUDtris::AddObject(FearGuiFormattedText, 2, 140, 198, 139);
	Control::Setvalue(Object::getName($HUDtris::BackgroundTop), "<B0,0:" @ $HUDtris::Art @ "HUDtrisScreenTop.png>");
	Control::Setvalue(Object::getName($HUDtris::BackgroundBottom), "<B0,0:" @ $HUDtris::Art @ "HUDtrisScreenBottom.png>");

	// make board frame
	$HUDtris::BoardFrame = HUDtris::AddObject(FearGuiFormattedText, $HUDtris::BoardXoffset, $HUDtris::BoardYoffset, $HUDtris::Columns * $HUDtris::BlockSize, $HUDtris::Rows * $HUDtris::BlockSize);

	// make grid
	for (%x = 0; %x < $HUDtris::Columns; %x++) {
		for (%y = 0; %y < $HUDtris::Rows; %y++)
			$HUDtris::Board[%x, %y] = HUDtris::AddObject(FearGuiFormattedText, ($HUDtris::BlockSize * %x) + $HUDtris::BoardXoffset, ($HUDtris::BlockSize * %y) + $HUDtris::BoardYoffset, $HUDtris::BlockSize, $HUDtris::BlockSize);
	}

	//board overlay, for end-game text and instructions
	$HUDtris::BoardOverlay = HUDtris::AddObject(FearGui::FearGuiMenu,$HUDtris::BoardXoffset - 3, $HUDtris::BoardYoffset - 3, $HUDtris::Columns * $HUDtris::BlockSize + 6, $HUDtris::Rows * $HUDtris::BlockSize + 6);
	$HUDtris::BoardOverlay2 = newObject("HUDtris::BoardOverlay2", FearGui::FearGuiMenu, 0, 0, $HUDtris::Columns * $HUDtris::BlockSize + 6, $HUDtris::Rows * $HUDtris::BlockSize + 6);
	addToSet($HUDtris::BoardOverlay, $HUDtris::BoardOverlay2);
	$HUDtris::BoardOverlayText = newObject("HUDtris::BoardOverlayText", FearGuiFormattedText, 0, 0, $HUDtris::Columns * $HUDtris::BlockSize + 6, $HUDtris::Rows * $HUDtris::BlockSize + 6);
	addToSet($HUDtris::BoardOverlay, $HUDtris::BoardOverlayText);
	Control::SetVisible(Object::getName($HUDtris::BoardOverlay), false);

	// clear board
	HUDtris::InitBoard();
	
	// make counter frames
	$HUDtris::HighScoreFrame = HUDtris::AddObject(FearGuiFormattedText, $HUDtris::StuffXoffset-79, $HUDtris::StuffYoffset + 16, 4 * $HUDtris::BlockSize, 14);
	$HUDtris::CurrentScoreFrame = HUDtris::AddObject(FearGuiFormattedText, $HUDtris::StuffXoffset-79, $HUDtris::StuffYoffset + 51, 4 * $HUDtris::BlockSize, 14);
	$HUDtris::LinesFrame = HUDtris::AddObject(FearGuiFormattedText, $HUDtris::StuffXoffset-79, $HUDtris::StuffYoffset + 86, 4 * $HUDtris::BlockSize, 14);
	$HUDtris::LevelFrame = HUDtris::AddObject(FearGuiFormattedText, $HUDtris::StuffXoffset-79, $HUDtris::StuffYoffset + 121, 4 * $HUDtris::BlockSize, 14);

	// make next piece frame
	$HUDtris::NextFrame = HUDtris::AddObject(FearGuiFormattedText, $HUDtris::StuffXoffset, $HUDtris::StuffYoffset + 160, 4 * $HUDtris::BlockSize, 4 * $HUDtris::BlockSize);

	// make next piece grid
	for (%x = 0; %x < 4; %x++) {
		for (%y = 0; %y < 4; %y++)
			$HUDtris::Next[%x, %y] = HUDtris::AddObject(FearGuiFormattedText,($HUDtris::BlockSize * %x) + $HUDtris::StuffXoffset, ($HUDtris::BlockSize * %y) + $HUDtris::StuffYoffset + 160, $HUDtris::BlockSize, $HUDtris::BlockSize);
	}

	// get next shape
	HUDtris::NextShape(floor(getRandom() * 100) % 7);

	// display the scores
	HUDtris::ShowScore();

	// show keys / instructions before game starts
	// 1.40 PORT: WaitMode schedules, and this now runs at autoexec time
	// (console.cs:291), before ConsoleScheduler is created (console.cs:309),
	// so HUDtris::onConnected calls it instead.
}

// set the score, high score, lines, level
function HUDtris::SetScore() {
	$HUDtris::CurrentScore += ($HUDtris::Level + 1) * $HUDtris::ScoreValue[$HUDtris::TempLines];
	if ($HUDtris::CurrentScore > $pref::HUDtris::HighScore) {
		$pref::HUDtris::HighScore = $HUDtris::CurrentScore;
		$HUDtris::NewHighScore = true;
	}
	$HUDtris::Lines += $HUDtris::TempLines;
	$HUDtris::LinesSoFar += $HUDtris::TempLines;
	if ($HUDtris::LinesSoFar > ($HUDtris::Level + 1) * 10) {
		$HUDtris::LinesSoFar = $HUDtris::LinesSoFar % (($HUDtris::Level + 1) * 10);
		$HUDtris::Level++;
	}
}

// display the score, high score, lines, level
function HUDtris::ShowScore() {
	Control::Setvalue(Object::getName($HUDtris::HighScoreFrame), "<jc><f2>" @ $pref::HUDtris::HighScore);
	Control::Setvalue(Object::getName($HUDtris::CurrentScoreFrame), "<jc><f2>" @ $HUDtris::CurrentScore);
	Control::Setvalue(Object::getName($HUDtris::LinesFrame), "<jc><f2>" @ $HUDtris::Lines);
	Control::Setvalue(Object::getName($HUDtris::LevelFrame), "<jc><f2>" @ $HUDtris::Level);
}

// clear the board, reset variables
function HUDtris::InitBoard() {
	for (%x = 0; %x < $HUDtris::Columns; %x++) {
		for (%y = 0; %y < $HUDtris::Rows; %y++) {
			HUDtris::SetBlock(%x, %y, 0);
			HUDtris::ColorBlock(%x, %y, 0);
		}
	}
	$HUDtris::Lines = 0;
	$HUDtris::Level = 0;
	$HUDtris::CurrentScore = 0;
	$HUDtris::LinesSoFar = 0;
	$HUDtris::NewHighScore = false;
	$HUDtris::Processing = false;
	if ($pref::HUDtris::HighScore <= 0) $pref::HUDtris::HighScore = 0;
}

// just show a bitmap/color in a block. (temporary,
// must still be HUDtris::ColorBlock()'ed to lock it)
function HUDtris::SetBlock(%x, %y, %color) {
	Control::SetValue(Object::getName($HUDtris::Board[%x, %y]), HUDtris::BlockMarkup(%color));
	}

// set the block to the appropriate color. (lock down the color)
function HUDtris::ColorBlock(%x, %y, %color) {
	$HUDtris::BoardColor[%x, %y] = %color;
	}

// make %shape the next tetrad, display in the 'next shape' window
function HUDtris::NextShape(%shape) {
	for (%x = 0; %x < 4; %x++) {
		for (%y = 0; %y < 4; %y++) {
			$HUDtris::NextShape[%x, %y] = $HUDtris::Shape[%shape, %y, %x];
			Control::SetValue(Object::getName($HUDtris::Next[%x, %y]), HUDtris::BlockMarkup($HUDtris::NextShape[%x, %y]));
		}
	}
	$HUDtris::NextShape = %shape;
}

// take the 'next shape', place it on the board for play
function HUDtris::PlaceShape() {
	while ($HUDtris::Processing) HUDtris::Nothing();
	
	for (%x = 0; %x < 4; %x++) {
		for (%y = 0; %y < 4; %y++) {
			$HUDtris::CurrentShape[%x, %y] = $HUDtris::NextShape[%x, %y];
		}
	}
	$HUDtris::X = 3;
	if ($HUDtris::NextShape == 0 || $HUDtris::NextShape == 3)
		$HUDtris::Y = -1;
	else
		$HUDtris::Y = 0;
		
	HUDtris::PlaceCurrentShape($HUDtris::X, $HUDtris::Y);

	if (HUDtris::IsValidLocation($HUDtris::X, $HUDtris::Y))
		return true;
	else
		return false;
}

// show the tetrad in the position %x, %y
function HUDtris::PlaceCurrentShape(%x, %y) {
	for (%i = 0; %i < 4; %i++) {
		for (%j = 0; %j < 4; %j++) {
			if ($HUDtris::CurrentShape[%i, %j] != 0)
				HUDtris::SetBlock(%x+%i, %y+%j, $HUDtris::CurrentShape[%i, %j]);
		}
	}
}

// lock the tetrad into the position %x, %y
function HUDtris::LockCurrentShape(%x, %y) {
	for (%i = 0; %i < 4; %i++) {
		for (%j = 0; %j < 4; %j++) {
			if ($HUDtris::CurrentShape[%i, %j] != 0)
				HUDtris::ColorBlock(%x+%i, %y+%j, $HUDtris::CurrentShape[%i, %j]);
		}
	}
}

// un-display the tetrad from position %x, %y
function HUDtris::RestoreBoard(%x, %y) {
	for (%i = 0; %i < 4; %i++) {
		for (%j = 0; %j < 4; %j++) {
			HUDtris::SetBlock(%x+%i, %y+%j, $HUDtris::BoardColor[%x+%i, %y+%j]);
		}
	}
}

// check to see if the tetrad can be placed at %x, %y
// returns true/false
function HUDtris::IsValidLocation(%x, %y) {
	for (%i = 0; %i < 4; %i++) {
		for (%j = 0; %j < 4; %j++) {
			if ($HUDtris::CurrentShape[%i, %j] != 0 && %x + %i > $HUDtris::Columns - 1)
				return false;
			else if ($HUDtris::CurrentShape[%i, %j] != 0 && %x + %i < 0)
				return false;
			else if ($HUDtris::CurrentShape[%i, %j] != 0 && %y + %j > $HUDtris::Rows - 1)
				return false;
			else if ($HUDtris::CurrentShape[%i, %j] != 0 && %y + %j < 0)
				return false;
			else if ($HUDtris::BoardColor[%x+%i, %y+%j] != 0 && $HUDtris::CurrentShape[%i, %j] != 0)
				return false;
		}
	}
	return true;
}

// rotate the tetrad in %direction
function HUDtris::Rotate(%direction) {
	if (%direction == clockwise) {
		for (%x = 0; %x < 4; %x++) {
			for (%y = 0; %y < 4; %y++) {
				%tempShape[%x, %y] = $HUDtris::CurrentShape[3 - %y, %x];	// 1.40 PORT: plain local name
			}
		}
	}
	else if (%direction == counterclockwise) {
		for (%x = 0; %x < 4; %x++) {
			for (%y = 0; %y < 4; %y++) {
				%tempShape[%x, %y] = $HUDtris::CurrentShape[%y, 3 - %x];
			}
		}
	}
	else return false;
	
	for (%x = 0; %x < 4; %x++) {
		for (%y = 0; %y < 4; %y++) {
			$HUDtris::CurrentShape[%x, %y] = %tempShape[%x, %y];
		}
	}
	return true;
}

// check to see if the tetrad can be rotated
function HUDtris::CanRotate(%direction) {
	if (!HUDtris::GetDisplayed()) return;
	HUDtris::Rotate(%direction);
	if (HUDtris::IsValidLocation($HUDtris::X, $HUDtris::Y)) {
		HUDtris::RestoreBoard($HUDtris::X, $HUDtris::Y);
		HUDtris::PlaceCurrentShape($HUDtris::X, $HUDtris::Y);
	}
	else {
		if (%direction == clockwise)
			HUDtris::Rotate(counterclockwise);
		else
			HUDtris::Rotate(clockwise);
	}
}

// move the tetrad
// first restore the board under it, then draw the tetrad
// in its new position
function HUDtris::MoveShape(%direction) {
	HUDtris::RestoreBoard($HUDtris::X, $HUDtris::Y);

	if (%direction == right)
		$HUDtris::X++;
	else if (%direction == left)
		$HUDtris::X--;
	else if (%direction == down)
		$HUDtris::Y++;

	HUDtris::PlaceCurrentShape($HUDtris::X, $HUDtris::Y);
}

// check to see if the tetrad can be moved in %direction
// returns true/false
function HUDtris::CanMove(%direction) {
	if (!HUDtris::GetDisplayed()) return true;
	%x = 0;
	%y = 0;
	if (%direction == right)
		%x = 1;
	else if (%direction == left)
		%x = -1;
	else if (%direction == down)
		%y = 1;

	if (HUDtris::IsValidLocation($HUDtris::X + %x, $HUDtris::Y + %y)) {
		HUDtris::MoveShape(%direction);
		return true;
	}
	else
		return false;
}

// inspired by writer's jump.cs, these 2 functions allow you to hold down
// a key to repeat a particular movement! Very useful!
function HUDtris::Move(%direction, %state, %speed) {
	if(%state) {
		$HUDtris::Moving[%direction] = 1;
		HUDTris::KeepMoving(%direction, %speed);
	}
	else
		$HUDtris::Moving[%direction] = 0;
}

function HUDtris::KeepMoving(%direction, %speed) {
	if($HUDtris::Moving[%direction]) {
		HUDtris::CanMove(%direction);
		schedule("HUDtris::KeepMoving(" @ %direction @ ", " @ %speed @ ");", %speed);
	}
}

// go through the board and see if there are any completed
// lines that can be deleted (and added to the lines counter)
function HUDtris::DeleteLines() {
	$HUDtris::Processing = true;
	$HUDtris::TempLines = 0;
	for (%row = 0; %row < $HUDtris::Rows; %row++) {
		%IncompleteRow = false;
		for (%x = 0; %x < $HUDtris::Columns; %x++)
			if ($HUDtris::BoardColor[%x, %row] == 0) %IncompleteRow = true;
					
		if (!%IncompleteRow) {
			$HUDtris::TempLines++;
			for (%y = %row-1; %y >= 0; %y--) {
				for (%x = 0; %x < $HUDtris::Columns; %x++) {
					HUDtris::ColorBlock(%x, %y+1, $HUDtris::BoardColor[%x, %y]);
					HUDtris::SetBlock(%x, %y+1, $HUDtris::BoardColor[%x, %y]);
				}
			}
			
			for (%x = 0; %x < $HUDtris::Columns; %x++) {
				HUDtris::ColorBlock(%x, 0, 0);
				HUDtris::SetBlock(%x, 0, 0);
			}
		}
	}
	$HUDtris::Processing = false;
}
	
// initiate a game.. set the keys up correctly, set up the board, etc..
function HUDtris::PlayMode() {
	if (!HUDtris::GetDisplayed()) return true;

	HUDtris::SetUpdateFunc(HUDtris::Update);
	HUDtris::BoardOverlayClear();
	HUDtris::InitBoard();

	$HUDtris::State = play;

	HUDtris::NextShape(floor(getRandom() * 100) % 7);
	HUDtris::PlaceShape();
	HUDtris::NextShape(floor(getRandom() * 100) % 7);
}

// game over! stop the hud from updating, display the appropriate board overlay,
// redefine the keys, and wait...
function HUDtris::WaitMode() {
	HUDtris::SetUpdateFunc(HUDtris::Nothing);

	HUDtris::NextShape();

	$HUDtris::State = nothing;

	Control::SetVisible(Object::getName($HUDtris::BoardOverlay), true);

	if ($HUDtris::NewHighScore) {
		HUDtris::BoardOverlayNewHighScore();
		schedule("HUDtris::BoardOverlayIntro();", 8);
	}
	else if ($HUDtris::CurrentScore > 0) {
		HUDtris::BoardOverlayEndGame();
		schedule("HUDtris::BoardOverlayIntro();", 8);
	}
	else {	
		HUDtris::BoardOverlayIntro();
	}

	schedule("$HUDtris::State = wait;", 2);
}

// turns the board overlay off
function HUDtris::BoardOverlayClear() {
	Control::SetVisible(Object::getName($HUDtris::BoardOverlay), false);
}

// display the keys/intro overlay
function HUDtris::BoardOverlayIntro() {
	// 1.40 PORT: no NewOpts branch; the toggle shows its modifier. All overlay
	// texts are one blank line shorter than 1.11's: 1.40's font is taller and the
	// 15th line was clipped by the 206 px board box.
	Control::SetValue(Object::getName($HUDtris::BoardOverlayText), "<jc><f1>version 1.1\n\n<f2>by Cowboy\n\n<f2>Keys:\n<f1>Toggle: " @ $HUDtris:KeyToggleMod @ " " @ $HUDtris:KeyToggle @ "\n\n<f2>Move:\n<f1>Left: " @ $HUDtris:KeyLeft @ "\nRight: " @ $HUDtris:KeyRight @ "\nDown: " @ $HUDtris:KeyDown @ "\nRotate: " @ $HUDtris:KeyRotate @ "\n<f1>Press a <f2>move\nkey <f1>to start\n");
}

// randomly pick an end-game overlay, depending on the level
function HUDtris::BoardOverlayEndGame() {
	if ($HUDtris::Level < 3)
		%overlay = floor(getRandom() * 100) % 4;
	else if ($HUDtris::Level < 6)
		%overlay = floor(getRandom() * 100) % 8;
	else
		%overlay = floor(getRandom() * 100) % 4 + 4;
	
	Control::SetValue(Object::getName($HUDtris::BoardOverlayText), HUDtris::SetOverlayText(%overlay));
}	

// chose the overlay text then!
function HUDtris::SetOverlayText(%i) {
	// 1.40 PORT: same words, re-broken. 1.40's font is wider and taller than
	// 1.11's, so lines are kept to ~12 characters and each text to 14 lines,
	// dropping blank lines where a long line had to split.
	if (%i == 1)
		return "<jc><f1>Well...\n\nThat's a\npretty lame\nscore!\n\nYou know?\n\n<f2>" @ $HUDtris::CurrentScore @ " points?\n\nYou made it\nto level " @ $HUDtris::Level @ "?\n<f1>Doh!\nTry again!\n";
	else if (%i == 2)
		return "<jc><f1>Improving...\n\nYou can\nstill do\nbetter!\n\n<f2>" @ $HUDtris::CurrentScore @ " points?\n\n<f1>My grandma\ncould score\nhigher!\n<f2>You made it\nto level " @ $HUDtris::Level @ "..\n<f1>Try again!\n";
	else if (%i == 3)
		return "<jc><f1>Ouch!\n\nCan you\ndo better?\n\n<f2>" @ $HUDtris::CurrentScore @ " points?\n\n<f1>I'm\nbeginning\nto have my\ndoubts!\n<f2>You made it\nto level " @ $HUDtris::Level @ "..\n<f1>Try again!\n";
	else if (%i == 4)
		return "<jc><f1>Wow!\n\nYou were\non a roll!\n\n<f2>" @ $HUDtris::CurrentScore @ " points..\n\n<f1>What\nhappened?\n<f2>You made it\nto level " @ $HUDtris::Level @ "!\n<f1>Don't give\nup..\nTry again!\n";
	else if (%i == 5)
		return "<jc><f1>Way Cool!\n\nYou're\ngetting\nbetter!\n\n<f2>" @ $HUDtris::CurrentScore @ " points!\n\nYou made it\nto level " @ $HUDtris::Level @ "!\n<f1>Can you top\nthat? I bet\nthat you can!\nTry again!\n";
	else if (%i == 6)
		return "<jc><f1>Well Done!\n\n<f2>" @ $HUDtris::CurrentScore @ " points!\n\n<f1>Better and\nbetter...\n\n<f2>You made it\nto level " @ $HUDtris::Level @ "!\n<f1>I could\nstill kick\nyour butt at\nCTF though!\nTry again!\n";
	else if (%i == 7)
		return "<jc><f1>Amazing!\n\n<f2>" @ $HUDtris::CurrentScore @ " points!\n\n<f1>That's\npretty darn\ngood!\n<f2>You made it\nto level " @ $HUDtris::Level @ "!\n<f1>Aren't you\nsupposed to\nbe playing\nTribes?\nTry again!\n";
	else
		return "<jc><f1>Hmmn...\n\nYou are\ntrying to\nwin, right?\n\n<f2>" @ $HUDtris::CurrentScore @ " points?\n\n<f1>That's it?\n\n<f2>You made it\nto level " @ $HUDtris::Level @ "?\n<f1>Ouch!\nTry again!\n";
}

// if there is a new high score, show it!
function HUDtris::BoardOverlayNewHighScore() {
	Control::SetValue(Object::getName($HUDtris::BoardOverlayText), "<jc><f1>Nice Work!\n\n<f2>You just\ngot a new\nHigh Score!\n\n" @ $pref::HUDtris::HighScore @ " points!\n\n<f1>You think you\nare the best?\n<f2>Well... you\nonly made it\nto level " @ $HUDtris::Level @ "!\n<f1>Try again!\n");
}	


function HUDtris::KeyPress(%pressed, %direction) {
	if ($HUDtris::State == nothing) return;

	else if (%pressed == 1) {
		if ($HUDtris::State == wait)
			HUDtris::PlayMode();
		else if ($HUDtris::State == play) {
			if (%direction == rotate)
				HUDtris::CanRotate(clockwise);
			else
				HUDtris::Move(%direction, true, 0.2);
		}
	}
	else if (%pressed == 0) {
		if ($HUDtris::State == Play) {
			if (%direction != rotate)
				HUDtris::Move(%direction, false);
		}
	}
}		

// whatever...
function HUDtris::Nothing() {
	// don't want to update at the moment
	// just do nothing, and return
	return 0.1;
}

// i suggested this function to Presto... to 'seed' the random number generator
function InitializeGetRandom() {
	echo("Seeding random number generator... " @ $pref::burn_randoms);
	for (%i=0; %i < $pref::burn_randoms; %i++) {
		GetRandom();
	}
	$pref::burn_randoms = floor(GetRandom() * 32768);
}

// 1.40 PORT: key binds. Presto's bindKey and the NewOpts page are gone. Each
// map below is HUDtris's own: newActionMap clears an existing map of the same
// name, so this must never name playMap.sae or actionMap.sae.
function HUDtris::BindKeys() {
	newActionMap("hudtrisToggle.sae");
	if ($HUDtris:KeyToggleMod == "")
		bindCommand(keyboard0, make, $HUDtris:KeyToggle, TO, "HUDtris::Toggle();");
	else
		bindCommand(keyboard0, make, $HUDtris:KeyToggleMod, $HUDtris:KeyToggle, TO, "HUDtris::Toggle();");

	newActionMap("hudtris.sae");
	bindCommand(keyboard0, make, $HUDtris:KeyLeft, TO, "HUDtris::KeyPress(1, left);");
	bindCommand(keyboard0, break, $HUDtris:KeyLeft, TO, "HUDtris::KeyPress(0, left);");
	bindCommand(keyboard0, make, $HUDtris:KeyRight, TO, "HUDtris::KeyPress(1, right);");
	bindCommand(keyboard0, break, $HUDtris:KeyRight, TO, "HUDtris::KeyPress(0, right);");
	bindCommand(keyboard0, make, $HUDtris:KeyDown, TO, "HUDtris::KeyPress(1, down);");
	bindCommand(keyboard0, break, $HUDtris:KeyDown, TO, "HUDtris::KeyPress(0, down);");
	bindCommand(keyboard0, make, $HUDtris:KeyRotate, TO, "HUDtris::KeyPress(1, rotate);");
	bindCommand(keyboard0, break, $HUDtris:KeyRotate, TO, "HUDtris::KeyPress(0, rotate);");
}

// the toggle map is live while connected, like DemoControls' demoMap
function HUDtris::onConnected() {
	if (!$HUDtris::TogglePushed) {
		pushActionMap("hudtrisToggle.sae");
		$HUDtris::TogglePushed = true;
	}
	if ($HUDtris::State != play)
		HUDtris::WaitMode();
}

function HUDtris::onLeaveServer() {
	HUDtris::KeysOff();
	if ($HUDtris::TogglePushed) {
		popActionMap("hudtrisToggle.sae");
		$HUDtris::TogglePushed = false;
	}
}

HUDtris::BindKeys();
HUDtris::MakeHUD();

Event::Attach(eventConnected, HUDtris::onConnected);
Event::Attach(eventLeaveServer, HUDtris::onLeaveServer);

InitializeGetRandom();

