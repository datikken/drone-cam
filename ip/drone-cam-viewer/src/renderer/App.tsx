import { MemoryRouter as Router, Routes, Route } from 'react-router-dom';
import tank from '../../assets/tank.png';
import './App.css';

function Hello() {
  return (
    <a href="/stream">
      <img width="200" alt="icon" src={tank} />
    </a>
  );
}

export default function App() {
  return (
    <Router>
      <Routes>
        <Route path="/" element={<Hello />} />
      </Routes>
    </Router>
  );
}
