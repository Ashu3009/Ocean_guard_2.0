import { useState, useEffect, useRef } from 'react'
import './App.css'

function App() {
  const [images, setImages] = useState({
    approved: {},
    suspected: {},
    warned: {},
    captured: {},
    manual: {},
    live: {}
  })
  const [connected, setConnected] = useState(false)
  const [uploading, setUploading] = useState(false)
  const ws = useRef(null)

  useEffect(() => {
    connectWebSocket()
    return () => {
      if (ws.current) ws.current.close()
    }
  }, [])

  const connectWebSocket = () => {
    ws.current = new WebSocket('ws://localhost:8001/ws')

    ws.current.onopen = () => {
      setConnected(true)
      console.log('Connected to OceanGuard')
    }

    ws.current.onclose = () => {
      setConnected(false)
      setTimeout(connectWebSocket, 2000)
    }

    ws.current.onmessage = (event) => {
      const msg = JSON.parse(event.data)

      if (msg.type === 'initial_state') {
        setImages(msg.data)
      } else if (msg.type === 'new_image') {
        setImages(prev => ({
          ...prev,
          [msg.category]: {
            ...prev[msg.category],
            [msg.data.id]: msg.data
          }
        }))
      } else if (msg.type === 'delete_image') {
        setImages(prev => {
          const newState = { ...prev }
          delete newState[msg.category][msg.image_id]
          return newState
        })
      } else if (msg.type === 'move_image') {
        setImages(prev => {
          const newState = { ...prev }
          delete newState[msg.from_category][msg.data.id]
          newState[msg.to_category][msg.data.id] = msg.data
          return newState
        })
      }
    }
  }

  const handleApprove = async (imageId) => {
    await fetch(`http://localhost:8001/api/approve/${imageId}`, { method: 'POST' })
  }

  const handleWarning = async (imageId) => {
    await fetch(`http://localhost:8001/api/warning/${imageId}`, { method: 'POST' })
  }

  const handleDelete = async (imageId) => {
    await fetch(`http://localhost:8001/api/delete/${imageId}`, { method: 'POST' })
  }

  const handleRemoteCapture = async () => {
    setUploading(true)
    try {
      const response = await fetch('http://localhost:8001/api/trigger-capture', {
        method: 'POST'
      })
      const result = await response.json()
      console.log('Capture triggered:', result)
    } catch (error) {
      console.error('Trigger failed:', error)
    } finally {
      setUploading(false)
    }
  }

  const ImageCard = ({ img, showActions = true, showDelete = false }) => (
    <div className="image-card">
      <img src={`data:image/jpeg;base64,${img.image}`} alt="Capture" />
      <div className="info">
        <span className="time">{new Date(img.timestamp).toLocaleTimeString()}</span>
        {img.mode === 'manual' && <span className="badge blue">MANUAL</span>}
        {img.mode === 'live' && <span className="badge green">LIVE</span>}
      </div>
      {showActions && (
        <div className="actions">
          <button onClick={() => handleApprove(img.id)} className="approve">
            Approve
          </button>
          <button onClick={() => handleWarning(img.id)} className="warning">
            Warning
          </button>
        </div>
      )}
      {showDelete && (
        <div className="actions">
          <button onClick={() => handleDelete(img.id)} className="delete">
            Delete
          </button>
        </div>
      )}
    </div>
  )

  return (
    <div className="app">
      <header>
        <h1>OceanGuard 2.0</h1>
        <div style={{ display: 'flex', gap: '15px', alignItems: 'center' }}>
          <button
            onClick={handleRemoteCapture}
            disabled={uploading}
            style={{
              padding: '10px 20px',
              backgroundColor: uploading ? '#666' : '#f87171',
              color: 'white',
              border: 'none',
              borderRadius: '8px',
              cursor: uploading ? 'not-allowed' : 'pointer',
              fontWeight: '600'
            }}
          >
            {uploading ? 'Capturing...' : 'Capture Manually'}
          </button>
          <span className={`status ${connected ? 'online' : 'offline'}`}>
            {connected ? 'LIVE' : 'Reconnecting...'}
          </span>
        </div>
      </header>

      <div className="grid-container">
        <section className="section manual">
          <h2>Manual Captures ({Object.keys(images.manual).length})</h2>
          <div className="grid">
            {Object.values(images.manual).map(img => (
              <ImageCard key={img.id} img={img} showActions={true} showDelete={true} />
            ))}
          </div>
        </section>

        <section className="section suspected">
          <h2>Warning({Object.keys(images.suspected).length})</h2>
          <div className="grid">
            {Object.values(images.suspected).map(img => (
              <ImageCard key={img.id} img={img} showActions={true} />
            ))}
          </div>
        </section>

        <section className="section warned">
          <h2>Warning Issued ({Object.keys(images.warned).length})</h2>
          <div className="grid">
            {Object.values(images.warned).map(img => (
              <ImageCard key={img.id} img={img} showActions={false} showDelete={true} />
            ))}
          </div>
        </section>

        <section className="section approved">
          <h2>Approved ({Object.keys(images.approved).length})</h2>
          <div className="grid">
            {Object.values(images.approved).map(img => (
              <ImageCard key={img.id} img={img} showActions={false} showDelete={true} />
            ))}
          </div>
        </section>

        <section className="section live">
          <h2>Live Stream - Auto Delete 4min ({Object.keys(images.live).length})</h2>
          <div className="grid">
            {Object.values(images.live).map(img => (
              <ImageCard key={img.id} img={img} showActions={true} />
            ))}
          </div>
        </section>
      </div>
    </div>
  )
}

export default App
