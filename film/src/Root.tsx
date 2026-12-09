import React from 'react';
import { Composition, Still } from 'remotion';
import { Thumbnail } from './island/Thumbnail';
import { FPS } from './components/Film';
import { islandFilm } from './island/IslandFilm';

export const Root: React.FC = () => (
  <>
  <Composition id="SafetyIsland" component={islandFilm.Component} durationInFrames={islandFilm.durationInFrames} fps={FPS} width={1920} height={1080}
    defaultProps={islandFilm.defaultProps} calculateMetadata={islandFilm.calculateMetadata} />
  <Still id="Thumbnail" component={Thumbnail} width={1920} height={1080} />
  </>
);
