.pragma library

function actionColor(theme, action) {
    if (action === "allow")
        return theme.colors.green || theme.accent
    if (action === "deny")
        return theme.colors.red || theme.foreground
    if (action === "reject")
        return theme.colors.orange || theme.colors.yellow || theme.accent
    return theme.colors.muted || theme.foreground
}

function durationKey(duration) {
    if (duration === "always")
        return "always"
    if (duration === "until restart")
        return "restart"
    if (duration === "once")
        return "once"
    return "temporary"
}

function shortTime(value) {
    if (!value)
        return ""
    var space = value.indexOf(" ")
    return space >= 0 ? value.substring(space + 1) : value
}

function uptime(seconds) {
    var total = Number(seconds || 0)
    if (total < 60)
        return total + "s"
    var minutes = Math.floor(total / 60)
    if (minutes < 60)
        return minutes + "m"
    var hours = Math.floor(minutes / 60)
    var rest = minutes % 60
    if (hours < 24)
        return hours + "h " + (rest < 10 ? "0" : "") + rest + "m"
    return Math.floor(hours / 24) + "d " + (hours % 24) + "h"
}

function number(value) {
    var n = Number(value || 0)
    return n.toLocaleString(Qt.locale(), "f", 0)
}

function host(prompt) {
    if (!prompt)
        return ""
    return prompt.dst || prompt.dstIp || ""
}
