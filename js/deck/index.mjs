import { ModuleRegistry } from './core/registry.mjs';
import { CaptureDeckModule } from './modules/capture.mjs';
import { ChatDeckModule } from './modules/chat.mjs';
import { PreviousPageModule, NextPageModule } from './modules/pages.mjs';
import { EmptySlotModule } from './modules/empty.mjs';

// Extension point: register another DeckModule subclass here. Layouts add it to the first free slot.
export function createModuleRegistry() {
    return new ModuleRegistry()
        .register(new CaptureDeckModule())
        .register(new ChatDeckModule())
        .register(new PreviousPageModule())
        .register(new NextPageModule())
        .register(new EmptySlotModule());
}
