import { createFilm } from '../components/Film';
import { Room } from './kit';
import { SCENE_COMPONENTS } from './scenes';
import { SCENES } from './script';

export const islandFilm = createFilm('island', SCENES.map((s) => ({ ...s })), SCENE_COMPONENTS, Room);
