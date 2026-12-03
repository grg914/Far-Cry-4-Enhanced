// Original FC4 Enhanced code, ES3/ActionScript 2 subset.
// Controlled host adapter, not a patch or a Dunia receiver. The host owns
// the native UINT64 token (never convert it to an ActionScript Number),
// verifies panel/clip provenance, and serializes all calls on the UI thread.
// host.open(rowId,0,1), read(), change(rowId,index), apply(payload), reset(),
// close() translate the existing FC4FpsMenu* C ABI to synchronous booleans
// (read returns a snapshot or null). No FSCommand2 or stock DataOptions calls.
// Host calls bindFocusedWidget AFTER native setData and on EVERY focus;
// call unbind before clip removal, and close before leaving the panel.
function FC4CreateFpsRowController(host, rowId) {
    if (typeof rowId != "number" || rowId != Math.floor(rowId) ||
        rowId < 0 || rowId > 2147483647 || !host) return null;
    var methods = ["open", "read", "change", "apply", "reset", "close"];
    for (var i = 0; i < methods.length; ++i)
        if (typeof host[methods[i]] != "function") return null;
    if (host.open(rowId, 0, 1) !== true) return null;
    var alive = true;
    var faulted = false;
    var busy = false;
    var binding = null;
    var snapshot = null;
    var validValue = function(value) {
        return typeof value == "number" && (value === 0 || value === 1);
    };
    var read = function() {
        var state = host.read();
        if (!state || state.index !== rowId || !validValue(state.value) ||
            typeof state.dirty != "boolean") {
            faulted = true;
            return false;
        }
        snapshot = {index: rowId, value: state.value, dirty: state.dirty};
        return true;
    };
    var row = function() {
        if (!alive || faulted || !snapshot) return null;
        // Fresh object/arrays: never reuse or mutate the game's DataOptions.
        return {sName: "Compteur FPS", sWidgetType: "Selection",
            sLocCurrentValues: ["Desactive", "FPS"],
            sDescription: ["Ne pas afficher le compteur.", "Afficher les images par seconde."],
            iCurrentValue: snapshot.value, iIndex: rowId,
            bIsNvidia: false, bIsLocked: "0", bEnabled: true};
    };
    var detach = function() {
        var previous = binding;
        binding = null; // invalidate before invoking the widget
        if (previous) previous.widget.setValueChangeFunction(null);
    };
    var bind = function(widget) {
        if (!alive || faulted || busy || !widget ||
            typeof widget.setValueChangeFunction != "function") return false;
        detach();
        var lease = {widget: widget};
        binding = lease;
        widget.setValueChangeFunction(function(value, description) {
            // The second argument is display metadata; never dispatch it.
            // Delayed callbacks from an old focus/clip are ignored.
            if (!alive || faulted || busy || binding !== lease || !validValue(value))
                return false;
            busy = true;
            var ok = false;
            try {
                ok = host.change(rowId, value) === true && read() &&
                    snapshot.value === value;
                if (!ok) faulted = true;
            } finally {
                busy = false;
            }
            return ok;
        });
        return true;
    };
    var transact = function(reset) {
        if (!alive || faulted || busy || !snapshot) return false;
        busy = true;
        var ok = false;
        try {
            // The row ID belongs to this isolated panel, not stock Dunia.
            ok = (reset ? host.reset() : host.apply(String(rowId) + ";" +
                String(snapshot.value) + ",")) === true;
            if (ok) {
                ok = read() && !snapshot.dirty;
                if (!ok) faulted = true;
            }
        } finally {
            busy = false;
        }
        // A reset changes the displayed index. Invalidate the old binding;
        // caller must rebuild from rowData and rebind after setData.
        if (ok && reset) detach();
        return ok;
    };
    if (!read()) {
        host.close();
        return null;
    }
    return {
        rowData: row,
        bindFocusedWidget: bind,
        unbind: function() {
            if (!alive || busy) return false;
            detach();
            return true;
        },
        apply: function() { return transact(false); },
        reset: function() { return transact(true); },
        isDirty: function() { return alive && !faulted && snapshot.dirty; },
        isFaulted: function() { return faulted; },
        close: function() {
            if (!alive || busy) return false;
            detach();
            if (host.close() !== true) {
                faulted = true; // allow another close attempt, nothing else
                return false;
            }
            alive = false;
            snapshot = null;
            return true;
        }
    };
}
