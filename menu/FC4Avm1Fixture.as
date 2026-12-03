// Original test code. No Dunia, native callback or real game data.
class FC4Avm1Fixture {
    static function check(ok, name) {
        if (ok !== true) {
            trace("FC4_AVM1_FAIL:" + name);
            throw new Error(name);
        }
        trace("FC4_AVM1_CASE:" + name);
    }
    static function main(root:MovieClip) {
        var active = false;
        var baseline = 0;
        var pending = 0;
        var id = 0;
        var changes = 0;
        var failApply = false;
        var failChange = false;
        var failClose = false;
        var host = {
            open: function(row, off, fps) {
                if (active || off !== 0 || fps !== 1) return false;
                active = true; id = row; pending = baseline; return true;
            },
            read: function() {
                if (!active) return null;
                return {index:id, value:pending, dirty:pending !== baseline};
            },
            change: function(row,value) {
                if (row !== id || failChange) return false;
                changes++; pending = value; return true;
            },
            apply: function(payload) {
                if (failApply || payload !== String(id)+";"+String(pending)+",") return false;
                baseline = pending; return true;
            },
            reset: function() { pending = baseline; return true; },
            close: function() {
                if (failClose) return false;
                active = false; return true;
            }
        };
        var create = FC4EnhancedFpsRow.FC4CreateFpsRowController;
        FC4Avm1Fixture.check(create(host,-1) === null && create(host,"731") === null,"invalid-id");
        var c = create(host,731);
        FC4Avm1Fixture.check(c != null && c.rowData().iCurrentValue === 0 &&
            c.rowData().sWidgetType === "Selection" && c.rowData().bIsNvidia === false &&
            c.rowData().sLocCurrentValues[1] === "FPS","open-row");
        var w = {callback:null,setValueChangeFunction:function(f) { this.callback=f; }};
        var w2 = {callback:null,setValueChangeFunction:function(f) { this.callback=f; }};
        FC4Avm1Fixture.check(c.bindFocusedWidget(w) === true,"bind");
        var old = w.callback;
        FC4Avm1Fixture.check(old("1") === false && old(2) === false && old(-1) === false &&
            old(0.5) === false && changes === 0,"invalid-value");
        FC4Avm1Fixture.check(old(1,"ignored") === true && c.isDirty() === true &&
            c.rowData().iCurrentValue === 1 && baseline === 0,"stage");
        FC4Avm1Fixture.check(c.unbind() === true && w.callback === null && old(0) === false &&
            c.bindFocusedWidget(w2) === true && old(0) === false,"focus-lease");
        failApply = true;
        FC4Avm1Fixture.check(c.apply() === false && c.isDirty() === true && baseline === 0,"apply-retry");
        failApply = false;
        FC4Avm1Fixture.check(c.apply() === true && c.isDirty() === false && baseline === 1,"apply");
        FC4Avm1Fixture.check(w2.callback(0) === true && c.isDirty() === true,"stage-off");
        var previous = w2.callback;
        FC4Avm1Fixture.check(c.reset() === true && c.rowData().iCurrentValue === 1 &&
            c.isDirty() === false && previous(0) === false && w2.callback === null,"reset");
        FC4Avm1Fixture.check(c.bindFocusedWidget(w2) === true && w2.callback(0) === true,"rebind");
        failClose = true;
        FC4Avm1Fixture.check(c.close() === false && c.isFaulted() === true &&
            c.rowData() === null && c.apply() === false,"close-retry");
        failClose = false;
        FC4Avm1Fixture.check(c.close() === true && baseline === 1 && active === false,"close-discard");
        var d = create(host,731);
        FC4Avm1Fixture.check(d != null && d.rowData().iCurrentValue === 1 &&
            d.bindFocusedWidget(w) === true,"reopen");
        failChange = true;
        FC4Avm1Fixture.check(w.callback(0) === false && d.isFaulted() === true &&
            d.rowData() === null && d.reset() === false && d.close() === true,"backend-fault");
        trace("FC4_AVM1_PASS");
    }
}
