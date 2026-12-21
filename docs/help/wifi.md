---
title: Wi-Fi
summary: Connect the MiSTer to a Wi-Fi network with the controller, test it, and save it so it reconnects after a restart.
github: docs/WIFI.md
---

# Wi-Fi

The Wi-Fi setup scans for networks, lets you type the password with an on-screen keyboard, tests the connection, and saves it only after the test works.

## What you need

1. **A Wi-Fi adapter** that the MiSTer recognises. Without one, the row is greyed out and shows "No adapter", with the reason "No Wi-Fi adapter is connected."
2. **The network name and password.** The password has 8 to 63 characters.

## Connect

1. Open **Settings → System → Network → Connect to Wi-Fi...**.
2. Wait while the page says "Looking for networks".
3. Under "Choose the Wi-Fi network to join", pick your network and press **A**. Each row shows Open or Secured and the signal (Strong, Fair or Weak, with dBm). For a hidden network choose **Connect to a hidden network** and type its name (1 to 32 characters).
4. Type the password. Keyboard keys: **D-pad** moves, **A** types, **X** deletes, **Y** adds a space, **Start** is Done and confirms the password, **B** goes back. The password is hidden; use the **Show** key to reveal it and **Hide** to cover it again. Open networks skip this step.
5. On "Test the connection" press **A**. The test temporarily switches the Wi-Fi connection.
6. When the page says "The connection works", press **A** to save so MiSTer reconnects after restart.
7. If the page asks for a two-letter country code (for example US), type it and confirm with **Start**. It only asks when MiSTer did not report one.
8. The page says "Wi-Fi saved". Restart MiSTer to connect automatically.

**B** cancels while you choose a network, on the test prompt, during the test and on the review. If the test fails or you cancel, the previous connection is restored and nothing is saved.

## What the messages mean

| You see | Meaning and what to do |
| --- | --- |
| No networks | The scan found nothing. Choose **Scan again** or enter the name yourself. |
| Not supported | The network's security type cannot be used here, so the row cannot be selected. |
| Password must be 8 to 63 characters | Type the password again. |
| Enter a network name with 1 to 32 characters | The hidden network name is empty or too long. |
| Could not connect to (name) | Nothing was saved and the previous connection is in use. Check the password and the signal, then try again. |
| Could not look for networks | Check that the Wi-Fi adapter is plugged in, then try again. |
| Could not save the network | The tested connection is active but not saved. Try again, or close to restore the previous connection. |

## Check the result

Open **Settings → System → Info**. Under Networking, "Wi-Fi" shows the address and "Wi-Fi network" the name.

## Good to know

- The password is never shown in clear text unless you press **Show**, and it is cleared from memory when the setup ends.
- Full technical notes: `docs/WIFI.md` in the repository.
