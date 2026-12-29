/******************************************************************************/
/*
 * File:    strip.js
 * Author:  Luke de Munk
 * Version: 0.10.0
 *
 * Brief:   XXX
 * 
 *          More information:
 *          https://github.com/LukedeMunk/zyrax-home-rgbw-led-strip-controller
 */
/******************************************************************************/
const powerControlsElem = document.querySelector("#power-controls");
const powerStatusElem = document.querySelector("#power-status");
const networkFormElem = document.querySelector("#network-form");

document.getElementById("strip-title").textContent = TEXT_STRIP_TITLE;
document.getElementById("power-title").textContent = TEXT_POWER;
document.getElementById("power-on").textContent = TEXT_POWER_ON;
document.getElementById("power-off").textContent = TEXT_POWER_OFF;
document.getElementById("configure-network").textContent = TEXT_CONFIGURE_NETWORK;
document.getElementById("ssid-label").textContent = TEXT_NETWORK_NAME;
document.getElementById("password-label").textContent = TEXT_WIFI_PASSWORD;
document.getElementById("hostname-label").textContent = TEXT_HOSTNAME;
document.getElementById("save-network").textContent = TEXT_SAVE_AND_RESTART;

powerControlsElem.addEventListener("click", async event => {
    const button = event.target.closest("button");
    if (!button) return;
    
    const buttons = powerControlsElem.querySelectorAll("button");
    buttons.forEach(item => item.disabled = true);

    try {
        await postCommand("set_power", {power: button.value});
        powerStatusElem.textContent = button.value === "1" ? TEXT_POWER_ON_RECEIVED : TEXT_POWER_OFF_RECEIVED;
    } catch (error) {
        powerStatusElem.textContent = TEXT_POWER_FAILED + " " + error.message;
    } finally {
        buttons.forEach(item => item.disabled = false);
    }
});

networkFormElem.addEventListener("submit", async event => {
    event.preventDefault();
    const submit = networkFormElem.querySelector("button");
    const status = document.querySelector("#network-status");
    submit.disabled = true;

    try {
        const fields = networkFormElem.elements;
        await postCommand("configure_network", {
            ssid: fields.namedItem("ssid").value,
            password: fields.namedItem("password").value,
            hostname: fields.namedItem("hostname").value
        });
        status.textContent = TEXT_NETWORK_SAVED;
    } catch (error) {
        status.textContent = TEXT_NETWORK_SAVE_FAILED + " " + error.message;
        submit.disabled = false;
    }
});

function postCommand(command, fields) {
    const body = Object.keys(fields).map(name =>
        encodeURIComponent(name) + "=" + encodeURIComponent(fields[name])
    ).join("&");

    return new Promise((resolve, reject) => {
        const request = new XMLHttpRequest();
        request.open("POST", "/api/v1/" + command);
        request.setRequestHeader("Content-Type", "application/x-www-form-urlencoded");
        request.responseType = "json";
        request.onload = () => {
            if (request.status >= 200 && request.status < 300) {
                resolve();
                return;
            }
            const detail = request.response && request.response.resultMessage;
            reject(new Error("HTTP " + request.status + (detail ? " (" + detail + ")" : "")));
        };
        request.onerror = () => reject(new Error(TEXT_CONTROLLER_UNREACHABLE));
        request.send(body);
    });
}
