---
title: Controllers
summary: Check that a controller works, pair a Bluetooth controller, set up its buttons and stick deadzone, give identical controllers their own mapping per USB port, and choose which button confirms in the GUI.
github: docs/CONTROLLER.md
---

# Controllers

The controller pages in Settings let you see whether a controller is recognised, test every button and stick, pair a Bluetooth controller, set up its buttons for MiSTer, keep identical controllers apart by USB port, and change how far a stick must move before a direction counts. Everything works with the controller alone.

## What you need

1. **A controller** that is plugged in (USB or a receiver) or ready to pair over Bluetooth.
2. **A Bluetooth adapter** only if you want to pair a controller. Without one, the pairing page says "This MiSTer has no Bluetooth adapter."

## Open the list

Open **Settings → Controllers → Controllers**. Every connected controller is a row, with its vendor and product ID, whether it has a hat, and whether a deadzone and a button mapping are set. If two identical controllers are connected, the row says "Shares its mapping with another identical controller below" (see [Mapping per port](#mapping-per-port)). The list has three groups: **Connected**, **Not connected** and **Settings**. The detail also shows the USB port and names every other controller with the same vendor and product ID, so you see which ones would share a mapping. **Not connected** holds the last 20 controllers the GUI has seen, greyed out. Their ID, port and whether a mapping or deadzone exists are shown; testing, the deadzone and the button mapping need the controller to be connected. **Settings** has **Clear controller history** (it forgets the controllers that are not connected, mappings and deadzones stay), the row **Mapping per port** and, with a Bluetooth adapter, **Connect new controller via Bluetooth**. With nothing connected and nothing remembered the page says "No controller connected"; plug one in and open the page again.

On a controller row:

| Button | What it does |
| --- | --- |
| **A** | Test controller |
| **X** | Stick deadzone (only shown when the controller has an analog stick) |
| **Y** | Set up buttons |
| **B** | Back |

## Test a controller

Press **A** on its row. Each button lights up while you hold it, the sticks show as moving dots, and a table lists every press with its button name and code. This is read-only. To leave, hold **Start** for 5 seconds. The page also leaves by itself after 30 seconds without any input ("No input, leaving in 30s").

## Connect a Bluetooth controller

1. Put the controller into pairing mode (see its manual).
2. On the controllers list, choose **Connect new controller via Bluetooth** (the last row) and press **A**.
3. Press **A** on "Find a Bluetooth controller". The search shows the time left and stops after two minutes.
4. When it finds the controller the page says "Found" and its name. Press **A** to continue to the button setup, or **B** for later.

## Set up the buttons

This teaches MiSTer which physical button is which. Use it when a controller has wrong or missing buttons in the MiSTer menu or in a core.

1. Press **Y** on the controller row, then **A** or Start on "Set up the buttons of ...".
2. The first step is **Start**: press the button you want to use as Start. It is also your way out.
3. Press the button the screen asks for, one step after another: D-pad directions, the four face buttons, L, R, L2 and R2 (the triggers), Select, both sticks (move each left and right, then up and down), a click of each stick (L3 and R3), then three menu steps: open the menu from inside a running game, "OK" and "Back" inside the menu. The pad drawing lights up the position that is asked for.
4. To skip a step, press **Start** once. A step with no input skips itself after a minute and the screen counts it down.
5. Steps for a part the controller does not have, such as triggers or a second stick, skip themselves. A trigger that is only an analog axis is recorded as one, so a core can read how far it is pressed.
6. At the end the page says "Button mapping saved" and how many buttons are set and how many were skipped.

The mapping is saved in the newer v4 format, which adds the analog L2 and R2 and the stick clicks L3 and R3. MiSTer still reads an older v3 file of the same controller when there is no v4 file. The file is `input_<ID>_v4.map` in `/media/fat/config/inputs/`. It is the default mapping: the MiSTer menu and every core without a mapping of its own use it, while a mapping made from inside a core (in the MiSTer menu) wins in that core.

To cancel, hold **Start** for 5 seconds. Nothing is saved then. Unplugging the controller also ends the setup with "The controller was disconnected".

## Mapping per port

Without this switch MiSTer identifies a controller only by its vendor and product ID, so two controllers of the same model share one mapping. That is a problem when two pads look the same to MiSTer but have different buttons, for example a 4-button and a 6-button pad of one maker, or two identical pads that should be set up differently.

Press **A** on the row **Mapping per port** in the controllers list. It asks first, then sets `controller_unique_mapping=1` in MiSTer.ini (with a backup) and rebuilds the list. MiSTer then also stores the USB port with each mapping, so a controller has to be plugged into the same port it was set up on. A Bluetooth controller follows its own address and does not depend on a port. On a controller row the detail then says "Its mapping belongs to this port" and shows the port.

After you switch it on or off, set up the buttons of every controller again. The ID changes with the option, so the old mappings no longer apply. Turning it off goes back to one mapping per model; the mappings made per port no longer apply either.

## Stick deadzone

Old controllers in particular rest slightly off centre, which shows as drift: the cursor creeps or a character walks by itself. The deadzone is how far a stick must move before it counts. Press **X** on a controller row with a stick. Move the stick to see its position. Press **Left** or **Right** to change the value ("Deadzone: 25 of 100") and **A** to save, or **B** to cancel. A higher value means a larger deadzone. The GUI writes the line `deadzone=0x045e02a1, 25` (vendor and product ID, value) to MiSTer.ini for you, with the ID the way MiSTer reads it. A controller without a stick shows "This controller has no analog stick to adjust".

## Choose the GUI buttons

Two rows in **Settings → Controllers** change this GUI only:

- **Face-button labels**: XBOX, PlayStation or Nintendo. This changes the letters shown, nothing else.
- **Confirm button**: **Bottom button** (default) or **Right button**. The other face button goes back. MiSTer menu and cores are not affected.

## When it fails

| You see | What to do |
| --- | --- |
| No controller connected | Plug the controller in, wait a moment, open the page again. |
| No new controller found | The two-minute search ended. Check that the controller is in pairing mode and try again. |
| The search could not start | Try again in a moment. |
| Could not save, or "The button mapping was not saved." | Try saving again. If it keeps failing, check the SD card. |
| MiSTer.ini could not be backed up or written. Nothing was changed. | Try again. The deadzone or the Mapping per port setting is not saved. |
| Two identical controllers change each other's buttons | Switch on **Mapping per port** and set up both again. |
| Setup cancelled | Nothing was saved. Run the setup again whenever you like. |

## Good to know

- A button or stick that answered one step is not accepted again for a later step in the same run.
- After the setup, you can run it again from the same page at any time.
- Full technical notes: `docs/CONTROLLER.md` in the repository.
