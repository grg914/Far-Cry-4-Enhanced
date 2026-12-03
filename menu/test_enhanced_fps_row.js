// Node tests exercise the untyped ES3 subset of the AS2 source.
// No claim that Node executes AVM1 or validates a Scaleform integration.
const assert = require("node:assert/strict");
const fs = require("node:fs");
const vm = require("node:vm");
const context = vm.createContext({});
vm.runInContext(fs.readFileSync(__dirname + "/EnhancedFpsRow.as", "utf8"), context);
const create = context.FC4CreateFpsRowController;
let active = false, baseline = 0, pending = 0, id, calls = [], failApply = false;
let failClose = false, failChange = false;
const host = {
    open(row, off, fps) {
        assert.equal(off, 0); assert.equal(fps, 1);
        if (active) return false;
        active = true; id = row; pending = baseline; return true;
    },
    read() { return active ? {index:id, value:pending, dirty:pending !== baseline} : null; },
    change(row,value) { calls.push(["change",row,value]); if (failChange) return false;
        pending = value; return true; },
    apply(payload) { calls.push(["apply",payload]); if (failApply) return false;
        assert.equal(payload, id + ";" + pending + ","); baseline = pending; return true; },
    reset() { calls.push(["reset"]); pending = baseline; return true; },
    close() { calls.push(["close"]); if (failClose) return false; active = false; return true; }
};
function widget() { return { callback:null, setValueChangeFunction(f) { this.callback=f; } }; }
assert.equal(create(host, NaN), null);
assert.equal(create(host, 2147483648), null);
assert.equal(create(host, "7"), null);
assert.equal(create({},7), null);
const c = create(host,731);
assert(c);
assert.equal(create(host,731),null);
const row = c.rowData();
assert.equal(row.sWidgetType,"Selection");
assert.equal(row.iCurrentValue,0);
assert.equal(row.bIsNvidia,false);
assert.equal(row.iIndex,731);
assert.deepEqual(Array.from(row.sLocCurrentValues),["Desactive","FPS"]);
row.sLocCurrentValues[0]="tampered";
assert.equal(c.rowData().sLocCurrentValues[0],"Desactive");
const w=widget(), w2=widget();
assert(c.bindFocusedWidget(w));
const old=w.callback;
for(const bad of [undefined, null, "1", 2, -1, NaN, 0.5, Infinity]) assert.equal(old(bad),false);
assert.equal(calls.length,0);
assert(old(1,"ignored")); assert(c.isDirty());
assert.equal(c.rowData().iCurrentValue,1);
assert(c.unbind()); assert.equal(w.callback,null); assert.equal(old(0),false);
assert(c.bindFocusedWidget(w2));
assert.equal(old(0),false);
failApply=true; assert.equal(c.apply(),false); assert(c.isDirty());
failApply=false; assert(c.apply()); assert(!c.isDirty());
assert(w2.callback(0)); assert(c.isDirty());
const beforeReset=w2.callback;
assert(c.reset()); assert.equal(c.rowData().iCurrentValue,1);
assert.equal(beforeReset(0),false); assert.equal(w2.callback,null);
assert(c.bindFocusedWidget(w2)); assert(w2.callback(0)); assert(c.isDirty());
failClose=true; assert.equal(c.close(),false); assert(c.isFaulted()); assert.equal(c.rowData(),null);
assert.equal(c.apply(),false);
failClose=false; assert(c.close()); assert.equal(c.close(),false);
assert.equal(baseline,1); // pending off was discarded
const d=create(host,731); assert(d); assert.equal(d.rowData().iCurrentValue,1);
assert(d.bindFocusedWidget(w)); failChange=true;
assert.equal(w.callback(0),false); assert(d.isFaulted()); assert.equal(d.rowData(),null);
assert.equal(d.reset(),false); assert(d.close());
console.log("Enhanced FPS row controller: all fixture cases passed");
