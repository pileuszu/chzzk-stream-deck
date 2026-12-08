// State polling is separate from the deck layout so keys can be reassigned safely.
class OutputModuleCards {
    constructor() {
        this.api = window.outputModules;
        this.busy = false;
        this.state = null;
        document.addEventListener('visibilitychange', () => {
            clearTimeout(this.timer);
            if (!document.hidden && this.api) this.refresh();
        });
        if (this.api && !document.hidden) this.refresh();
        else this.render();
    }
    render() { window.deck?.setOutputs(this.state); }
    message(text, error = false) { window.deck?.notify(text, error); }
    scheduleRefresh() {
        clearTimeout(this.timer);
        if (!document.hidden) this.timer = setTimeout(() => this.refresh(), 3000);
    }
    async readStatus(poll) {
        try {
            const reply = await this.api.status();
            if (!reply.ok) throw new Error(reply.error);
            if (poll && this.poll !== poll) return;
            this.state = reply.data;
            this.statusError = '';
        } catch (error) {
            if (poll && this.poll !== poll) return;
            this.state = null;
            if (this.statusError !== error.message) this.message(error.message, true);
            this.statusError = error.message;
        }
    }
    async refreshDevices() {
        if (!this.api?.devices || this.deviceRefreshPending || this.state?.supported === false) return;
        this.deviceRefreshPending = true;
        this.render();
        try {
            const reply = await this.api.devices();
            if (!reply.ok) throw new Error(reply.error);
            this.devices = reply.data;
        } catch (error) { this.message(error.message, true); }
        finally { this.deviceRefreshPending = false; this.render(); }
    }
    async refresh() {
        clearTimeout(this.timer);
        if (!this.api || this.poll || this.busy || document.hidden) return;
        const poll = {};
        this.poll = poll;
        await this.readStatus(poll);
        if (this.poll !== poll) return;
        this.poll = null;
        this.render();
        this.scheduleRefresh();
    }
    action(action) { return this.request('action', action); }
    configure(payload) { return this.request('configure', payload); }
    configureCamera(payload) { return this.request('configureCamera', payload); }
    configureNdi(payload) { return this.request('configureNdi', payload); }
    async request(method, payload) {
        if (this.busy || !this.api) return;
        clearTimeout(this.timer);
        // A status request started before the command may resolve after its final status.
        this.poll = null;
        this.busy = true;
        this.lastError = '';
        this.lastErrorScope = method === 'configureNdi' || /ndi/.test(payload) ? 'ndi' : method === 'configure' || /local/.test(payload) ? 'local' : '';
        this.render();
        this.message('처리 중…');
        try {
            const reply = await this.api[method](payload);
            if (!reply.ok) throw new Error(reply.error);
            this.message(reply.data.message);
            return true;
        } catch (error) { this.lastError = error.message; this.message(error.message, true); return false; }
        finally {
            await this.readStatus();
            this.busy = false;
            this.render();
            this.scheduleRefresh();
        }
    }
}
