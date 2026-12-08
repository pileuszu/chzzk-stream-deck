import { DeckModule } from '../core/module.mjs';
import { ObsDeckModule } from './obs.mjs';
import { NdiDeckModule } from './ndi.mjs';

const panel = {
    id: 'capture-panel', view: 'capture',
    html: `<section id="capture-panel" class="module-screen capture-panel" data-deck-view="capture" aria-label="캡처와 송출" hidden>
        <div class="capture-destinations">
            <div class="capture-destination-picker" role="group" aria-label="출력 방식">
                <button type="button" data-capture-output="obs" aria-controls="local-capture-panel" aria-pressed="true">OBS 로컬</button>
                <button type="button" data-capture-output="ndi" aria-controls="output-panel" aria-pressed="false">NDI 송신</button>
            </div>
            <span id="capture-active-output" role="status"></span>
            <button type="button" id="capture-refresh-devices" class="text-button">장치 새로고침</button>
        </div>
        <div class="capture-output-body"></div>
    </section>`
};

export class CaptureDeckModule extends DeckModule {
    constructor() {
        super({ id: 'capture', label: '캡처·송출', icon: 'obs', accent: '#8df2bd', tint: '#244537',
            description: '화면과 오디오를 선택해 로컬 OBS 또는 NDI로 보냅니다.', panel });
        this.destinations = new Map([['obs', new ObsDeckModule()], ['ndi', new NdiDeckModule()]]);
        this.selected = 'obs';
    }
    bind(context) {
        const element = document.getElementById(panel.id);
        const body = element.querySelector('.capture-output-body');
        for (const destination of this.destinations.values()) {
            destination.mount(context, body);
            document.getElementById(destination.panel.id).removeAttribute('data-deck-view');
        }
        this.buttons = [...element.querySelectorAll('[data-capture-output]')];
        for (const button of this.buttons)
            this.listen(button, 'click', () => this.select(context, button.dataset.captureOutput), context);
        this.deviceButton = document.getElementById('capture-refresh-devices');
        this.listen(this.deviceButton, 'click', () => context.outputs?.refreshDevices(), context);
    }
    select(context, id) {
        if (id !== this.selected) this.destinations.get(this.selected).onLeave(context);
        this.selected = id;
        const active = this.destinations.get(id);
        active.onEnter(context);
        for (const destination of this.destinations.values()) {
            const section = document.getElementById(destination.panel.id);
            section.hidden = destination !== active;
            if (!section.hidden) section.querySelector('.panel-body').scrollTop = 0;
        }
        for (const button of this.buttons)
            button.setAttribute('aria-pressed', String(button.dataset.captureOutput === id));
        this.refresh(context);
    }
    onEnter(context) {
        this.select(context, this.selected);
        if (!context.outputs?.devices) return context.outputs?.refreshDevices();
    }
    onLeave(context) { this.destinations.get(this.selected).onLeave(context); }
    getState({ deck }) { return { active: Boolean(deck.outputs?.local?.running || deck.outputs?.ndi?.running) }; }
    refresh(context) {
        for (const destination of this.destinations.values()) destination.refresh(context);
        this.deviceButton.disabled = !context.outputs?.api?.devices || context.outputs.deviceRefreshPending ||
            context.deck.outputs?.supported === false;
        const { local, ndi } = context.deck.outputs || {};
        document.getElementById('capture-active-output').textContent =
            local?.running ? 'OBS 전달 중' : ndi?.running ? 'NDI 송신 중' : '';
    }
    dispose() {
        for (const destination of this.destinations.values()) destination.dispose();
        super.dispose();
    }
}
