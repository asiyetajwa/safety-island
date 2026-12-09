import React from 'react';
import { Composition } from 'remotion';
import { FPS } from './components/Film';
import { islandFilm } from './island/IslandFilm';

export const Root: React.FC = () => (
  <Composition id="SafetyIsland" component={islandFilm.Component} durationInFrames={islandFilm.durationInFrames} fps={FPS} width={1920} height={1080}
    defaultProps={islandFilm.defaultProps} calculateMetadata={islandFilm.calculateMetadata} />
);
